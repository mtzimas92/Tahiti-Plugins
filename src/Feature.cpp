#include "Feature.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

#include "windows.h"

namespace Tbue
{

static const Jarvis::PluginApi* s_api = nullptr;

void SetApi(const Jarvis::PluginApi* api) { s_api = api; }
const Jarvis::PluginApi* Api() { return s_api; }

static bool FolderOf(HMODULE module, wchar_t* out)
{
    const DWORD length = GetModuleFileNameW(module, out, MAX_PATH);
    wchar_t* slash = length != 0 && length < MAX_PATH ? wcsrchr(out, L'\\') : nullptr;
    if (!slash)
        return false;

    slash[1] = 0;
    return true;
}

// Never replaces a file that is already in the new folder.
static void MoveOldFiles(const wchar_t* from, const wchar_t* to)
{
    static const wchar_t* const kNames[] =
    {
        L"loot_filter*.txt", L"loot_profile*.txt", L"loot_holdkey.txt", L"loot_panel_log.txt", L"ui_layout.txt", L"ui_panels.txt",
        L"buff_hidden.txt", L"buff_log.txt", L"dps_history.txt", L"dps_log.txt", L"hp_log.txt", L"roster_favorites.txt",
        L"tbue_plugin.log", L"TbueCrash",
    };

    std::vector<std::wstring> found;
    for (const wchar_t* name : kNames)
    {
        WIN32_FIND_DATAW data;
        HANDLE find = FindFirstFileW((std::wstring(from) + name).c_str(), &data);
        if (find == INVALID_HANDLE_VALUE)
            continue;

        do found.push_back(data.cFileName); while (FindNextFileW(find, &data));
        FindClose(find);
    }

    for (const std::wstring& name : found)
        MoveFileW((from + name).c_str(), (to + name).c_str());
}

const wchar_t* DataFolder()
{
    static const std::wstring s_folder = []
    {
        wchar_t exe[MAX_PATH], plugins[MAX_PATH];
        if (!FolderOf(nullptr, exe))
            return std::wstring();

        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<const wchar_t*>(&DataFolder), &self);
        if (!self || !FolderOf(self, plugins))
            return std::wstring(exe);

        const std::wstring folder = std::wstring(plugins) + L"Tahiti\\";
        if (folder.size() > 200 || (!CreateDirectoryW(folder.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS))
            return std::wstring(exe);

        MoveOldFiles(exe, folder.c_str());
        return folder;
    }();

    return s_folder.c_str();
}

// tbue_plugin.log in the data folder, started fresh with each launch.
void Log(const char* format, ...)
{
    static bool s_started = false;

    const std::wstring path = std::wstring(DataFolder()) + L"tbue_plugin.log";

    FILE* file = nullptr;
    if (_wfopen_s(&file, path.c_str(), s_started ? L"a" : L"w") != 0 || !file)
        return;

    s_started = true;

    va_list args;
    va_start(args, format);
    std::vfprintf(file, format, args);
    va_end(args);
    std::fputc('\n', file);
    std::fclose(file);
}

static bool WriteBytes(void* target, const void* data, size_t size)
{
    DWORD oldProtection = 0;
    if (!VirtualProtect(target, size, PAGE_EXECUTE_READWRITE, &oldProtection))
        return false;

    std::memcpy(target, data, size);
    VirtualProtect(target, size, oldProtection, &oldProtection);
    FlushInstructionCache(GetCurrentProcess(), target, size);
    return true;
}

void Feature::Fail(const char* reason)
{
    if (m_on)
        Log("%s: OFF (%s)", m_name, reason);

    m_on = false;
}

bool Feature::Expect(uint64_t rva, const void* expected, size_t size)
{
    std::vector<uint8_t> current(size);
    if (s_api->Read(s_api->GetPointer(rva), current.data(), size) && std::memcmp(current.data(), expected, size) == 0)
        return true;

    char reason[64];
    std::snprintf(reason, sizeof(reason), "unexpected game code at 0x%llX", static_cast<unsigned long long>(rva));
    Fail(reason);
    return false;
}

bool Feature::ExpectCall(uint64_t rva, uint64_t target)
{
    uint8_t call[5] = { 0xE8 };
    const int32_t distance = static_cast<int32_t>(static_cast<int64_t>(target) - static_cast<int64_t>(rva + 5));
    std::memcpy(call + 1, &distance, sizeof(distance));
    return Expect(rva, call, sizeof(call));
}

void Feature::HookRaw(void* target, void* detour, void** original)
{
    if (!m_on)
        return;

    if (!target || !s_api->CreateHook(target, detour, original))
    {
        char reason[64];
        std::snprintf(reason, sizeof(reason), "could not hook %p", target);
        Fail(reason);
        return;
    }

    m_hooks.push_back(target);
}

void Feature::Patch(uint64_t rva, const void* expected, const void* replacement, size_t size)
{
    if (!m_on || !Expect(rva, expected, size))
        return;

    const uint8_t* before = static_cast<const uint8_t*>(expected);
    const uint8_t* after = static_cast<const uint8_t*>(replacement);
    m_patches.push_back({ static_cast<uint8_t*>(s_api->GetPointer(rva)), { before, before + size }, { after, after + size }, false });
}

void Feature::Queue()
{
    for (void* target : m_hooks)
    {
        if (m_on && !s_api->QueueEnableHook(target))
            Fail("could not queue a hook");
    }

    if (!m_on)
        Remove();
}

void Feature::WritePatches()
{
    for (BytePatch& patch : m_patches)
    {
        if (!m_on)
            return;

        patch.written = WriteBytes(patch.target, patch.replacement.data(), patch.replacement.size());
        if (!patch.written)
        {
            Fail("could not write to game memory");
            Remove();
            return;
        }
    }

    if (m_on)
        Log("%s: on (%zu hooks, %zu patches)", m_name, m_hooks.size(), m_patches.size());
}

bool Feature::RestoreBytes()
{
    bool restored = true;
    for (BytePatch& patch : m_patches)
    {
        if (!patch.written)
            continue;

        patch.written = !WriteBytes(patch.target, patch.original.data(), patch.original.size());
        restored = restored && !patch.written;
    }
    return restored;
}

bool Feature::Remove()
{
    m_on = false;

    bool removed = RestoreBytes();
    for (void* target : m_hooks)
        removed = s_api->RemoveHook(target) && removed;

    m_hooks.clear();
    return removed;
}

void Feature::Disable()
{
    m_on = false;

    RestoreBytes();
    for (void* target : m_hooks)
        s_api->QueueDisableHook(target);
}

}  // namespace Tbue
