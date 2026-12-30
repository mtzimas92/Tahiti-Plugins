#include "CrashReport.h"

#include <atomic>
#include <cstdio>
#include <cstring>

#include "windows.h"

#include <dbghelp.h>

namespace Tbue::CrashReport
{

namespace
{

void WriteCrashReport(EXCEPTION_POINTERS* ep);

std::atomic<bool> s_reported = false;
LPTOP_LEVEL_EXCEPTION_FILTER s_clientFilter = nullptr;
using SetFilterFn = LPTOP_LEVEL_EXCEPTION_FILTER WINAPI(LPTOP_LEVEL_EXCEPTION_FILTER);
SetFilterFn* s_setFilterOriginal = nullptr;

void GetReportBase(wchar_t* out, size_t count)
{
    wchar_t dir[MAX_PATH];
    swprintf_s(dir, L"%sTbueCrash", DataFolder());
    CreateDirectoryW(dir, nullptr);

    SYSTEMTIME t;
    GetLocalTime(&t);
    swprintf_s(out, count, L"%s\\crash_%04d%02d%02d_%02d%02d%02d", dir, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
}

LONG WINAPI CrashFilter(EXCEPTION_POINTERS* ep)
{
    WriteCrashReport(ep);

    if (s_clientFilter)
        return s_clientFilter(ep);

    return EXCEPTION_EXECUTE_HANDLER;
}

LPTOP_LEVEL_EXCEPTION_FILTER WINAPI SetUnhandledExceptionFilterHook(LPTOP_LEVEL_EXCEPTION_FILTER filter)
{
    // The client installs its own filter; keep it and call it after ours.
    LPTOP_LEVEL_EXCEPTION_FILTER previous = s_clientFilter;
    s_clientFilter = filter;
    return previous;
}

void WriteCrashReport(EXCEPTION_POINTERS* ep)
{
    if (!ep || s_reported.exchange(true))
        return;

    wchar_t base[MAX_PATH], path[MAX_PATH + 8];
    GetReportBase(base, MAX_PATH);

    // Minidump.
    swprintf_s(path, L"%s.dmp", base);
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE)
    {
        MINIDUMP_EXCEPTION_INFORMATION info{ GetCurrentThreadId(), ep, FALSE };
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file,
            static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithThreadInfo), &info, nullptr, nullptr);
        CloseHandle(file);
    }

    // Short text report: code, address, module + offset, registers.
    swprintf_s(path, L"%s.txt", base);
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"w") == 0 && f)
    {
        const EXCEPTION_RECORD* r = ep->ExceptionRecord;
        const uint8_t* addr = static_cast<const uint8_t*>(r->ExceptionAddress);

        char module[MAX_PATH] = "?";
        uint64_t offset = 0;
        HMODULE mod = nullptr;
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(addr), &mod) && mod)
        {
            GetModuleFileNameA(mod, module, MAX_PATH);
            offset = static_cast<uint64_t>(addr - reinterpret_cast<const uint8_t*>(mod));
        }

        fprintf(f, "Exception 0x%08lX at %p\nModule: %s + 0x%llX\n", r->ExceptionCode, r->ExceptionAddress, module, offset);
        if ((r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION || r->ExceptionCode == EXCEPTION_IN_PAGE_ERROR) && r->NumberParameters >= 2)
            fprintf(f, "Access violation: %s address 0x%llX\n", r->ExceptionInformation[0] == 0 ? "reading" : (r->ExceptionInformation[0] == 1 ? "writing" : "executing"), static_cast<unsigned long long>(r->ExceptionInformation[1]));
        fprintf(f, "Thread: %lu\n", GetCurrentThreadId());
        const CONTEXT* c = ep->ContextRecord;
        fprintf(f, "RIP %016llX RSP %016llX RBP %016llX\nRAX %016llX RBX %016llX RCX %016llX RDX %016llX\nRSI %016llX RDI %016llX R8  %016llX R9  %016llX\n",
            c->Rip, c->Rsp, c->Rbp, c->Rax, c->Rbx, c->Rcx, c->Rdx, c->Rsi, c->Rdi, c->R8, c->R9);
        fclose(f);
    }
}

}  // namespace

// kernelbase holds the real SetUnhandledExceptionFilter; kernel32 forwards to it.
void Setup(Feature& feature)
{
    HMODULE module = GetModuleHandleW(L"kernelbase.dll");
    void* target = module ? reinterpret_cast<void*>(GetProcAddress(module, "SetUnhandledExceptionFilter")) : nullptr;
    feature.Hook(target, &SetUnhandledExceptionFilterHook, &s_setFilterOriginal);
}

// The hook keeps any filter the client sets later; the one it already has is kept here.
void Start()
{
    s_clientFilter = s_setFilterOriginal(CrashFilter);
}

void Stop()
{
    if (s_setFilterOriginal)
        s_setFilterOriginal(s_clientFilter);
}

}  // namespace Tbue::CrashReport
