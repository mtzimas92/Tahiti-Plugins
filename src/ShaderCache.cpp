#include "ShaderCache.h"

#include <cstdio>
#include <cstring>
#include <io.h>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "windows.h"

#include <d3d9.h>

// The game makes its shaders when it needs them, thousands on a zone change and hundreds in one frame while running, and it throws
// them away and makes them again. That time is a freeze. So:
//   1. a shader that was made once is kept, and the game gets the same one again
//   2. the code of each new shader is written to Plugins\Tahiti\shaders.bin, and the next start makes them ahead of time,
//      a few milliseconds per frame, so the start itself takes no longer
// The idea is from Mekanation's MHO Master Patch.
//
// Shaders never change after they are made and survive a device reset, so sharing them is safe.

namespace Tbue::ShaderCache
{

namespace
{

constexpr uint64_t kRhi = 0x2C25C78;        // GDynamicRHI
constexpr uint64_t kRhiVtable = 0x21F0818;  // FD3D9DynamicRHI
constexpr size_t kRhiDirect3D = 0x2C;       // FD3D9DynamicRHI: IDirect3D9*, the device comes after it

// Places in the vtables of IDirect3D9 and IDirect3DDevice9
constexpr int kCreateDevice = 16;
constexpr int kPresent = 17;
constexpr int kCreateVertexShader = 91;
constexpr int kCreatePixelShader = 106;

constexpr double kFrameBudgetMs = 6;
constexpr size_t kMaxTokens = 65536;
constexpr size_t kMaxFileBytes = 192u << 20;
constexpr char kFileHeader[8] = { 'T', 'B', 'S', 'H', '0', '0', '0', '1' };

// One shader in the file: this, then the code.
struct Record
{
    uint32_t kind;  // the shader's version token: FFFExxxx vertex, FFFFxxxx pixel
    uint32_t tokens;
};

struct Shader
{
    IUnknown* object;
    bool saved;  // already in the file
};

using CreateDeviceFn = HRESULT STDMETHODCALLTYPE(IDirect3D9*, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS*, IDirect3DDevice9**);
using PresentFn = HRESULT STDMETHODCALLTYPE(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*);
using CreateVertexFn = HRESULT STDMETHODCALLTYPE(IDirect3DDevice9*, const DWORD*, IDirect3DVertexShader9**);
using CreatePixelFn = HRESULT STDMETHODCALLTYPE(IDirect3DDevice9*, const DWORD*, IDirect3DPixelShader9**);

CreateDeviceFn* s_createDevice = nullptr;
PresentFn* s_present = nullptr;
CreateVertexFn* s_createVertex = nullptr;
CreatePixelFn* s_createPixel = nullptr;

std::recursive_mutex s_lock;
IDirect3DDevice9* s_device = nullptr;
std::unordered_map<uint64_t, Shader> s_shaders;

FILE* s_file = nullptr;           // new shaders go to its end
std::vector<uint8_t> s_waiting;   // the file as it was at the start, until all of it is made
size_t s_next = 0;
int s_made = 0, s_failed = 0, s_reused = 0;
double s_madeMs = 0;

double NowMs()
{
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    return 1000.0 * now.QuadPart / frequency.QuadPart;
}

std::wstring FilePath() { return std::wstring(DataFolder()) + L"shaders.bin"; }

bool IsShader(uint32_t version) { return (version >> 16) == 0xFFFE || (version >> 16) == 0xFFFF; }

// Number of tokens with the end token, or 0 when this is not shader code of version 2 or 3.
size_t CountTokens(const DWORD* code, size_t max)
{
    if (max < 2 || !IsShader(code[0]) || ((code[0] >> 8) & 0xFF) < 2 || ((code[0] >> 8) & 0xFF) > 3)
        return 0;

    for (size_t i = 1; i < max;)
    {
        const DWORD token = code[i];
        if (token == 0x0000FFFF)
            return i + 1;

        // A comment has its length in the upper half, an instruction in bits 24 to 27.
        i += 1 + ((token & 0xFFFF) == 0xFFFE ? (token >> 16) & 0x7FFF : (token >> 24) & 0xF);
    }
    return 0;
}

uint64_t Key(const DWORD* code, size_t tokens)
{
    uint64_t hash = 14695981039346656037ULL ^ tokens;
    for (size_t i = 0; i < tokens; i++)
    {
        hash = (hash ^ code[i]) * 1099511628211ULL;
        hash ^= hash >> 32;
    }
    return hash;
}

HRESULT Make(IDirect3DDevice9* device, const DWORD* code, IUnknown** out)
{
    return (code[0] >> 16) == 0xFFFE ? s_createVertex(device, code, reinterpret_cast<IDirect3DVertexShader9**>(out))
        : s_createPixel(device, code, reinterpret_cast<IDirect3DPixelShader9**>(out));
}

void Save(const DWORD* code, size_t tokens, Shader& shader)
{
    if (!s_file || shader.saved)
        return;

    const Record record = { code[0], static_cast<uint32_t>(tokens) };
    if (fwrite(&record, sizeof(record), 1, s_file) != 1 || fwrite(code, 4, tokens, s_file) != tokens)
    {
        fclose(s_file);
        s_file = nullptr;
        return;
    }
    shader.saved = true;
}

// What the game calls for each shader
HRESULT Get(IDirect3DDevice9* device, const DWORD* code, IUnknown** out)
{
    std::lock_guard<std::recursive_mutex> guard(s_lock);

    const size_t tokens = code && out && device == s_device ? CountTokens(code, kMaxTokens) : 0;
    if (tokens == 0)
        return D3DERR_NOTFOUND;

    Shader& shader = s_shaders[Key(code, tokens)];
    if (!shader.object)
    {
        const HRESULT result = Make(device, code, &shader.object);
        if (FAILED(result) || !shader.object)
        {
            shader.object = nullptr;
            return D3DERR_NOTFOUND;
        }
        Save(code, tokens, shader);
    }
    else
        s_reused++;

    shader.object->AddRef();
    *out = shader.object;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE CreateVertexHook(IDirect3DDevice9* device, const DWORD* code, IDirect3DVertexShader9** out)
{
    if (code && (code[0] >> 16) == 0xFFFE && Get(device, code, reinterpret_cast<IUnknown**>(out)) == D3D_OK)
        return D3D_OK;
    return s_createVertex(device, code, out);
}

HRESULT STDMETHODCALLTYPE CreatePixelHook(IDirect3DDevice9* device, const DWORD* code, IDirect3DPixelShader9** out)
{
    if (code && (code[0] >> 16) == 0xFFFF && Get(device, code, reinterpret_cast<IUnknown**>(out)) == D3D_OK)
        return D3D_OK;
    return s_createPixel(device, code, out);
}

// The next shader in the file, or null at its end or where it is damaged. A crash can cut the last one off.
const DWORD* NextInFile(size_t& position, size_t& tokens)
{
    Record record;
    if (position + sizeof(record) > s_waiting.size())
        return nullptr;

    std::memcpy(&record, s_waiting.data() + position, sizeof(record));
    if (record.tokens < 2 || record.tokens > kMaxTokens || position + sizeof(record) + record.tokens * 4ull > s_waiting.size())
        return nullptr;

    const DWORD* code = reinterpret_cast<const DWORD*>(s_waiting.data() + position + sizeof(record));
    if (code[0] != record.kind || CountTokens(code, record.tokens) != record.tokens)
        return nullptr;

    tokens = record.tokens;
    position += sizeof(record) + record.tokens * 4ull;
    return code;
}

void ReadFile()
{
    const std::wstring path = FilePath();
    if (FILE* file = _wfopen(path.c_str(), L"rb"))
    {
        _fseeki64(file, 0, SEEK_END);
        const long long size = _ftelli64(file);
        _fseeki64(file, 0, SEEK_SET);
        if (size > 0 && static_cast<size_t>(size) <= kMaxFileBytes)
        {
            s_waiting.resize(static_cast<size_t>(size));
            if (fread(s_waiting.data(), 1, s_waiting.size(), file) != s_waiting.size())
                s_waiting.clear();
        }
        fclose(file);
    }

    // Where the good part ends. A file that is too big or not ours starts over.
    size_t good = 0;
    if (s_waiting.size() >= sizeof(kFileHeader) && std::memcmp(s_waiting.data(), kFileHeader, sizeof(kFileHeader)) == 0)
    {
        good = sizeof(kFileHeader);
        size_t tokens = 0;
        // Known from here on, so one the game asks for before we get to it is not written again.
        while (const DWORD* code = NextInFile(good, tokens))
            s_shaders[Key(code, tokens)].saved = true;
    }
    s_waiting.resize(good);
    s_next = good ? sizeof(kFileHeader) : 0;

    s_file = _wfopen(path.c_str(), good ? L"r+b" : L"wb");
    if (!s_file)
        return;

    if (good)
    {
        _chsize_s(_fileno(s_file), static_cast<long long>(good));
        _fseeki64(s_file, 0, SEEK_END);
    }
    else
        fwrite(kFileHeader, sizeof(kFileHeader), 1, s_file);
}

void MakeAhead(IDirect3DDevice9* device)
{
    const double start = NowMs();
    double now = start;
    size_t tokens = 0;
    while (now - start < kFrameBudgetMs)
    {
        const DWORD* code = NextInFile(s_next, tokens);
        if (!code)
        {
            Log("shader cache: %d shaders from earlier sessions made in %.0f ms, %d failed", s_made, s_madeMs + now - start, s_failed);
            std::vector<uint8_t>().swap(s_waiting);
            return;
        }

        Shader& shader = s_shaders[Key(code, tokens)];
        if (shader.object)
            continue;

        if (SUCCEEDED(Make(device, code, &shader.object)) && shader.object)
            s_made++;
        else
        {
            shader.object = nullptr;
            s_failed++;
        }
        now = NowMs();
    }
    s_madeMs += now - start;
}

HRESULT STDMETHODCALLTYPE PresentHook(IDirect3DDevice9* device, const RECT* source, const RECT* target, HWND window, const RGNDATA* dirty)
{
    {
        std::lock_guard<std::recursive_mutex> guard(s_lock);
        if (device == s_device && !s_waiting.empty())
            MakeAhead(device);
    }
    return s_present(device, source, target, window, dirty);
}

template <typename T>
void SetSlot(void** vtable, int slot, T* hook, T** original)
{
    if (vtable[slot] == reinterpret_cast<void*>(hook))
        return;

    DWORD protection = 0;
    if (!VirtualProtect(&vtable[slot], sizeof(void*), PAGE_EXECUTE_READWRITE, &protection))
        return;

    *original = reinterpret_cast<T*>(vtable[slot]);
    InterlockedExchangePointer(&vtable[slot], reinterpret_cast<void*>(hook));
    VirtualProtect(&vtable[slot], sizeof(void*), protection, &protection);
}

HRESULT STDMETHODCALLTYPE CreateDeviceHook(IDirect3D9* direct3D, UINT adapter, D3DDEVTYPE type, HWND window, DWORD flags, D3DPRESENT_PARAMETERS* parameters, IDirect3DDevice9** out)
{
    std::lock_guard<std::recursive_mutex> guard(s_lock);

    // Our shaders would keep an old device alive, and a new device cannot use them.
    for (auto& entry : s_shaders)
    {
        if (entry.second.object)
            entry.second.object->Release();
        entry.second.object = nullptr;
    }
    s_device = nullptr;

    const HRESULT result = s_createDevice(direct3D, adapter, type, window, flags, parameters, out);
    if (FAILED(result) || !out || !*out)
        return result;

    s_device = *out;
    void** vtable = *reinterpret_cast<void***>(s_device);
    SetSlot(vtable, kCreateVertexShader, &CreateVertexHook, &s_createVertex);
    SetSlot(vtable, kCreatePixelShader, &CreatePixelHook, &s_createPixel);
    SetSlot(vtable, kPresent, &PresentHook, &s_present);
    return result;
}

}  // namespace

void Setup(Feature& feature)
{
    uint8_t* rhi = nullptr;
    void* rhiVtable = nullptr;
    void* direct3D = nullptr;
    void** vtable = nullptr;
    void* createDevice = nullptr;

    if (!Api()->Read(Api()->GetPointer(kRhi), &rhi, sizeof(rhi)) || !rhi || !Api()->Read(rhi, &rhiVtable, sizeof(rhiVtable))
        || rhiVtable != Api()->GetPointer(kRhiVtable))
        return feature.Fail("the game does not use Direct3D 9");

    if (!Api()->Read(rhi + kRhiDirect3D, &direct3D, sizeof(direct3D)) || !direct3D || !Api()->Read(direct3D, &vtable, sizeof(vtable))
        || !vtable || !Api()->Read(&vtable[kCreateDevice], &createDevice, sizeof(createDevice)))
        return feature.Fail("no Direct3D object");

    ReadFile();
    feature.Hook(createDevice, &CreateDeviceHook, &s_createDevice);
}

void Stop()
{
    std::lock_guard<std::recursive_mutex> guard(s_lock);
    if (s_file)
        fclose(s_file);
    s_file = nullptr;
    s_waiting.clear();
    Log("shader cache: %zu shaders known, %d reused", s_shaders.size(), s_reused);
}

}  // namespace Tbue::ShaderCache
