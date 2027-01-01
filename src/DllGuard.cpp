#include "DllGuard.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

#include "windows.h"

#include <aclapi.h>
#include <bcrypt.h>
#include <psapi.h>
#include <softpub.h>
#include <winternl.h>
#include <wintrust.h>

#include "GameDlls.h"

namespace Tbue::DllGuard
{

namespace
{

constexpr uint64_t kLogin = 0x17583E0;         // ClientApp: builds the login data from the settings and sends it
constexpr uint64_t kStringAssign = 0x595960;   // basic_string::assign(const char*, size_t)
constexpr size_t kAppSettings = 0x48;          // ClientApp::m_clientAppSettingsPostCoreInit
constexpr size_t kTrustMachine = 0x548;        // settings: TwoFactorTrustMachine, an unused text the client sends with each login
constexpr size_t kStringBuffer = 8;            // String: the basic_string
constexpr size_t kStringExternal = 0x40;       // String: external buffer, used instead of the basic_string when set

// Other Jarvis plugins that may be in the Plugins folder.
constexpr const char* kPlugins[] = {
    "d4462c831ab06a1adb802e7e9c8f85cf32093da2bbc3a15cbfdba755043f4530",  // approved plugin
};

// Harmless programs that add a file to every game, wherever they are installed. Only the name is checked, so the login report lists them with
// their fingerprint and the server can refuse one (BannedClientFiles).
constexpr const wchar_t* kAllowedNames[] = {
    L"reshade64.dll",  // ReShade
    L"dock64.dll",     // ObjectDock
    L"yolo64.dll",     // YoloMouse
};

constexpr NTSTATUS kAccessDenied = static_cast<NTSTATUS>(0xC0000022L);

using LdrLoadDllFn = NTSTATUS NTAPI(PWSTR searchPath, PULONG flags, PUNICODE_STRING name, PVOID* module);
using LoginFn = uint64_t __fastcall(uint8_t* app, void* a, void* b, void* c);
using AssignFn = void __fastcall(void* string, const char* text, size_t length);

LdrLoadDllFn* s_loadOriginal = nullptr;
LoginFn* s_loginOriginal = nullptr;
const char* s_version = "";
std::wstring s_windowsDir;  // lower case, ends with a backslash
std::wstring s_gameDir;     // folder of the game exe, the same way
std::atomic<bool> s_loggedIn = false;
bool s_wine = false;         // Linux: the "Windows" is Wine, whose system files belong to the player and are not signed

std::string Narrow(const std::wstring& text)
{
    std::string out(text.size() * 3, 0);
    out.resize(WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), static_cast<int>(out.size()), nullptr, nullptr));
    return out;
}

// Full path in lower case, without the \\?\ prefix.
std::wstring FullPath(const std::wstring& path)
{
    wchar_t buffer[2048];
    const DWORD length = GetFullPathNameW(path.c_str(), 2048, buffer, nullptr);
    std::wstring full = length > 0 && length < 2048 ? std::wstring(buffer, length) : path;
    if (full.compare(0, 4, L"\\\\?\\") == 0 && full.compare(0, 8, L"\\\\?\\UNC\\") != 0)
        full.erase(0, 4);

    CharLowerBuffW(full.data(), static_cast<DWORD>(full.size()));
    return full;
}

std::wstring ModulePath(HMODULE module)
{
    wchar_t buffer[2048];
    const DWORD length = GetModuleFileNameW(module, buffer, 2048);
    return length > 0 && length < 2048 ? FullPath(std::wstring(buffer, length)) : std::wstring();
}

HMODULE ModuleOf(const void* address)
{
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(address), &module);
    return module;
}

bool StartsWith(const std::wstring& text, const std::wstring& start) { return text.compare(0, start.size(), start) == 0; }

bool Exists(const std::wstring& path)
{
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

// Some folders inside the Windows folder can be written by everyone, so the owner of the file decides.
bool IsOwnedByWindows(const std::wstring& path)
{
    PSID owner = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner, nullptr, nullptr, nullptr, &descriptor) != ERROR_SUCCESS)
        return false;

    bool owned = IsWellKnownSid(owner, WinLocalSystemSid) || IsWellKnownSid(owner, WinBuiltinAdministratorsSid);
    if (!owned)
    {
        BYTE installer[SECURITY_MAX_SID_SIZE];
        wchar_t domain[64];
        DWORD sidSize = sizeof(installer), domainSize = 64;
        SID_NAME_USE use;
        owned = LookupAccountNameW(nullptr, L"NT SERVICE\\TrustedInstaller", installer, &sidSize, domain, &domainSize, &use) && EqualSid(owner, installer);
    }

    LocalFree(descriptor);
    return owned;
}

// SHA-256 in lower case, or empty when the file cannot be read.
std::string HashFile(const std::wstring& path)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return std::string();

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
    CloseHandle(file);

    if (!ok)
        return std::string();

    char text[65];
    for (int i = 0; i < 32; i++)
        std::snprintf(text + i * 2, 3, "%02x", digest[i]);

    return text;
}

bool IsGameFile(const std::string& hash)
{
    for (const char* known : kGameDlls)
        if (hash == known)
            return true;

    return false;
}

bool IsSigned(const std::wstring& path)
{
    WINTRUST_FILE_INFO file{ sizeof(file) };
    file.pcwszFilePath = path.c_str();

    WINTRUST_DATA data{ sizeof(data) };
    data.dwUIChoice = WTD_UI_NONE;
    data.fdwRevocationChecks = WTD_REVOKE_NONE;
    data.dwUnionChoice = WTD_CHOICE_FILE;
    data.pFile = &file;
    data.dwStateAction = WTD_STATEACTION_VERIFY;
    data.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL;  // never goes online

    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    const LONG result = WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &data);
    data.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &data);
    return result == ERROR_SUCCESS;
}

// Graphics mods live next to the game exe. The Plugins folder is only for this plugin and the ones in kPlugins.
bool IsModPlace(const std::wstring& path) { return StartsWith(path, s_gameDir) && !StartsWith(path, s_gameDir + L"plugins\\"); }

bool IsKnownPlugin(const std::wstring& path)
{
    if (!StartsWith(path, s_gameDir + L"plugins\\"))
        return false;

    const std::string hash = HashFile(path);
    for (const char* known : kPlugins)
        if (hash == known)
            return true;

    return false;
}

// Wine's own libraries, and the ones Steam's Proton adds (DXVK, the Steam client). Refusing them stops the game before the login screen.
bool IsWineFile(const std::wstring& path)
{
    return s_wine && (StartsWith(path, s_windowsDir) || StartsWith(path, s_windowsDir.substr(0, 3) + L"program files (x86)\\steam\\"));
}

bool IsAllowedName(const std::wstring& path)
{
    if (StartsWith(path, s_gameDir + L"plugins\\"))
        return false;

    const std::wstring name = path.substr(path.find_last_of(L'\\') + 1);
    for (const wchar_t* allowed : kAllowedNames)
        if (name == allowed)
            return true;

    return false;
}

bool MayLoad(const std::wstring& path)
{
    if (IsWineFile(path) || IsAllowedName(path))
        return true;

    if (StartsWith(path, s_windowsDir) && IsOwnedByWindows(path))
        return true;

    if (IsModPlace(path) && (!s_loggedIn || IsGameFile(HashFile(path))))
        return true;

    return IsKnownPlugin(path) || IsSigned(path);
}

// The file that a load by name would use, or empty when it is not in one of the usual places.
std::wstring Resolve(std::wstring name)
{
    const size_t slash = name.find_last_of(L"\\/");
    if (name.find(L'.', slash == std::wstring::npos ? 0 : slash) == std::wstring::npos)
        name += L".dll";

    if (slash != std::wstring::npos)
    {
        const std::wstring path = FullPath(name);
        return Exists(path) ? path : std::wstring();
    }

    for (const std::wstring& path : { s_gameDir + name, s_windowsDir + L"system32\\" + name, s_windowsDir + name })
        if (Exists(path))
            return FullPath(path);

    return std::wstring();
}

// Checking a signature while Windows is inside another DLL's start code could lock up the game.
bool IsInsideDllStart()
{
    const uint8_t* peb = reinterpret_cast<const uint8_t*>(NtCurrentTeb()->ProcessEnvironmentBlock);
    const CRITICAL_SECTION* loaderLock = *reinterpret_cast<CRITICAL_SECTION* const*>(peb + 0x110);
    return loaderLock && loaderLock->OwningThread == reinterpret_cast<HANDLE>(static_cast<uintptr_t>(GetCurrentThreadId()));
}

NTSTATUS NTAPI LoadHook(PWSTR searchPath, PULONG flags, PUNICODE_STRING name, PVOID* module)
{
    const DWORD error = GetLastError();

    if (name && name->Buffer && name->Length && !IsInsideDllStart())
    {
        const std::wstring path = Resolve(std::wstring(name->Buffer, name->Length / sizeof(wchar_t)));
        if (!path.empty() && !GetModuleHandleW(path.c_str()) && !MayLoad(path))
        {
            Log("DLL guard: blocked %s", Narrow(path).c_str());
            if (module) *module = nullptr;
            return kAccessDenied;
        }
    }

    SetLastError(error);
    return s_loadOriginal(searchPath, flags, name, module);
}

struct Findings
{
    std::string refused;  // names of loaded DLLs that are not allowed, separated by commas
    std::string mods;     // name:fingerprint of loaded DLLs that are allowed but not part of the game
};

std::string ReportName(const std::wstring& path)
{
    std::string name = Narrow(path.substr(path.find_last_of(L'\\') + 1));
    for (char& c : name)
        if (c == '|' || c == ',' || c == ':') c = '_';
    return name;
}

Findings CheckLoaded()
{
    constexpr int kMaxMods = 60;  // a full ReShade set is about ten files
    Findings found;
    HMODULE modules[1024];
    DWORD needed = 0;
    if (!EnumProcessModules(GetCurrentProcess(), modules, sizeof(modules), &needed))
    {
        found.refused = "?";
        return found;
    }

    const HMODULE exe = GetModuleHandleW(nullptr);
    const HMODULE self = ModuleOf(reinterpret_cast<const void*>(&LoadHook));
    const HMODULE jarvis = ModuleOf(reinterpret_cast<const void*>(Api()->GetPointer));

    int mods = 0;
    for (DWORD i = 0; i < needed / sizeof(HMODULE) && i < 1024; i++)
    {
        if (modules[i] == exe || modules[i] == self || modules[i] == jarvis)
            continue;

        const std::wstring path = ModulePath(modules[i]);
        if (IsModPlace(path) || IsAllowedName(path))
        {
            const std::string hash = HashFile(path);
            if (IsGameFile(hash))
                continue;

            if (!hash.empty() && ++mods <= kMaxMods)
            {
                found.mods += (found.mods.empty() ? "" : ",") + ReportName(path) + ":" + hash.substr(0, 16);
                continue;
            }
        }
        else if (MayLoad(path))
            continue;

        Log("DLL guard: not allowed but loaded: %s", Narrow(path).c_str());
        if (found.refused.size() < 200)
            found.refused += (found.refused.empty() ? "" : ",") + ReportName(path);
    }
    return found;
}

uint64_t __fastcall LoginHook(uint8_t* app, void* a, void* b, void* c)
{
    if (uint8_t* settings = app ? *reinterpret_cast<uint8_t**>(app + kAppSettings) : nullptr)
    {
        s_loggedIn = true;
        const Findings found = CheckLoaded();
        const std::string report = std::string("tbue|") + s_version + "|" + found.refused + "|" + found.mods;

        uint8_t* text = settings + kTrustMachine;
        *reinterpret_cast<const char**>(text + kStringExternal) = nullptr;
        static_cast<AssignFn*>(Api()->GetPointer(kStringAssign))(text + kStringBuffer, report.c_str(), report.size());
        Log("DLL guard: login report %s", report.c_str());

        if (!found.refused.empty())
        {
            const std::string message = "These files were added to the game by another program and are not allowed:\n\n" + found.refused
                + "\n\nClose that program and start the game again. The server may refuse this login.";
            MessageBoxA(GetActiveWindow(), message.c_str(), "Marvel Heroes", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
        }
    }

    return s_loginOriginal(app, a, b, c);
}

}  // namespace

void Setup(Feature& feature, const char* pluginVersion)
{
    s_version = pluginVersion;

    wchar_t buffer[MAX_PATH];
    const UINT length = GetSystemWindowsDirectoryW(buffer, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
        return feature.Fail("no Windows folder");

    s_windowsDir = FullPath(buffer) + L"\\";
    // The name can be hidden in Wine's settings; the mark in the file's header cannot
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    s_wine = GetProcAddress(ntdll, "wine_get_version") || std::memcmp(reinterpret_cast<const char*>(ntdll) + 0x40, "Wine ", 5) == 0;
    s_gameDir = ModulePath(nullptr);
    s_gameDir.erase(s_gameDir.find_last_of(L'\\') + 1);

    static const uint8_t login[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x48, 0x89, 0x7C, 0x24, 0x18, 0x4C };
    static const uint8_t assign[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x49 };
    if (!feature.Expect(kLogin, login, sizeof(login)) || !feature.Expect(kStringAssign, assign, sizeof(assign)))
        return;

    // LoadLibrary, window hooks and injectors all end up in LdrLoadDll.
    void* load = reinterpret_cast<void*>(GetProcAddress(ntdll, "LdrLoadDll"));
    feature.Hook(load, &LoadHook, &s_loadOriginal);
    feature.Hook(Api()->GetPointer(kLogin), &LoginHook, &s_loginOriginal);
}

void Start()
{
    const ULONGLONG start = GetTickCount64();
    const Findings found = CheckLoaded();
    Log("DLL guard:%s checked the loaded DLLs in %llu ms. Not allowed: %s. Mods: %s", s_wine ? " Wine," : "", GetTickCount64() - start,
        found.refused.empty() ? "none" : found.refused.c_str(), found.mods.empty() ? "none" : found.mods.c_str());
}

}  // namespace Tbue::DllGuard
