// The game imports Direct3DCreate9 from d3d9.dll and calls it again each time it creates its graphics device
// (FD3D9DynamicRHI::UpdateD3DDeviceFromViewports), which first happens after the plugins are loaded. Pointing that import at
// DXVK's Direct3DCreate9 is therefore enough: the device, and everything made from it, comes from DXVK.
//
// The earlier calls (hardware survey, display mode check) were made before this plugin was loaded. They used Windows
// Direct3D and released it again.
#include "Dxvk.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

#include "windows.h"

#include <bcrypt.h>

namespace Tbue::Dxvk
{

namespace
{

// RVAs in the 1.52.0.1700 executable (image base 0x140000000).
constexpr uint64_t kCreateThunk = 0x1C4B606;   // jmp [Direct3DCreate9 import], the only user of the import
constexpr uint64_t kCreateImport = 0x1DBC7E0;  // import table entry of d3d9.dll!Direct3DCreate9

constexpr const wchar_t* kFileName = L"d3d9_dxvk.dll";

using CreateFn = void* WINAPI(UINT sdkVersion);  // IDirect3D9* Direct3DCreate9(UINT)

CreateFn* s_dxvkCreate = nullptr;
CreateFn* s_windowsCreate = nullptr;
std::atomic<bool> s_logged = false;

void* WINAPI CreateHook(UINT sdkVersion)
{
    void* direct3D = s_dxvkCreate(sdkVersion);
    const bool first = !s_logged.exchange(true);

    if (direct3D)
    {
        if (first)
            Log("Direct3D on DXVK: in use");

        return direct3D;
    }

    if (first)
        Log("Direct3D on DXVK: DXVK could not start (no Vulkan driver?), using Windows Direct3D");

    return s_windowsCreate(sdkVersion);
}

// Lower case, with the backslash at the end. Empty when it cannot be found.
std::wstring FolderOf(HMODULE module)
{
    wchar_t buffer[MAX_PATH];
    const DWORD length = GetModuleFileNameW(module, buffer, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
        return std::wstring();

    std::wstring path(buffer, length);
    path.erase(path.find_last_of(L'\\') + 1);
    CharLowerBuffW(path.data(), static_cast<DWORD>(path.size()));
    return path;
}

// True when the function belongs to a DLL inside the Windows folder, and not to a d3d9.dll that sits next to the game.
bool IsFromWindows(const void* function)
{
    HMODULE module = nullptr;
    if (!function || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            static_cast<LPCWSTR>(function), &module))
        return false;

    wchar_t buffer[MAX_PATH];
    const UINT length = GetSystemWindowsDirectoryW(buffer, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
        return false;

    std::wstring windows(buffer, length);
    if (windows.back() != L'\\')
        windows += L'\\';

    CharLowerBuffW(windows.data(), static_cast<DWORD>(windows.size()));

    const std::wstring folder = FolderOf(module);
    return !folder.empty() && folder.compare(0, windows.size(), windows) == 0;
}

// SHA-256 in lower case of an open file, or empty when it cannot be read.
std::string HashOf(HANDLE file)
{
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    UCHAR digest[32];
    bool ok = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 && BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) >= 0;

    std::string buffer(1 << 20, 0);
    DWORD read = 0;
    while (ok && (ok = ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr) != 0) && read > 0)
        ok = BCryptHashData(hash, reinterpret_cast<PUCHAR>(buffer.data()), read, 0) >= 0;

    ok = ok && BCryptFinishHash(hash, digest, sizeof(digest), 0) >= 0;

    if (hash) BCryptDestroyHash(hash);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);

    if (!ok)
        return std::string();

    char text[65];
    for (int i = 0; i < 32; i++)
        std::snprintf(text + i * 2, 3, "%02x", digest[i]);

    return text;
}

}  // namespace

void Setup(Feature& feature)
{
    // jmp [rip + (kCreateImport - (kCreateThunk + 6))]
    static const uint8_t thunk[] = { 0xFF, 0x25, 0xD4, 0x11, 0x17, 0x00 };
    if (!feature.Expect(kCreateThunk, thunk, sizeof(thunk)))
        return;

    if (GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version"))
        return feature.Fail("Wine or Proton already runs Direct3D 9 on DXVK");

    // A d3d9.dll next to the game (ReShade, dgVoodoo, DXVK itself, the MHO graphics proxy) already stands in for Direct3D.
    // Going around it would switch it off.
    void* windowsCreate = nullptr;
    if (!Api()->Read(Api()->GetPointer(kCreateImport), &windowsCreate, sizeof(windowsCreate)) || !IsFromWindows(windowsCreate))
        return feature.Fail("another d3d9.dll next to the game already replaces Direct3D");

    const std::wstring folder = FolderOf(nullptr);
    if (folder.empty())
        return feature.Fail("no game folder");

    const std::wstring path = folder + kFileName;

    // The file stays open, without write sharing, from the check until it is loaded, so it cannot be swapped in between.
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return feature.Fail("d3d9_dxvk.dll is not next to the game exe");

    if (HashOf(file) != kSha256)
    {
        CloseHandle(file);
        return feature.Fail("d3d9_dxvk.dll is not the DXVK 3.1.1 file this plugin was tested with");
    }

    const HMODULE module = LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    CloseHandle(file);

    if (!module)
        return feature.Fail("d3d9_dxvk.dll could not be loaded");

    s_dxvkCreate = reinterpret_cast<CreateFn*>(reinterpret_cast<void*>(GetProcAddress(module, "Direct3DCreate9")));
    s_windowsCreate = reinterpret_cast<CreateFn*>(windowsCreate);

    if (!s_dxvkCreate)
        feature.Fail("d3d9_dxvk.dll has no Direct3DCreate9");

    void* hook = reinterpret_cast<void*>(&CreateHook);
    feature.Patch(kCreateImport, &windowsCreate, &hook, sizeof(hook));

    if (!feature.IsOn())
        FreeLibrary(module);
}

}  // namespace Tbue::Dxvk
