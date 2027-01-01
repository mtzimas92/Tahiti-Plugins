// Glue for the MHO Master Patch UI code (src/MasterUI/*.c, compiled as C). Resolves the game's addresses, installs the
// detours that replace the patch's call-site hooks, and makes the bigger mouse cursor. Every address is checked first.
#include "MasterUI.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "windows.h"
#include <intrin.h>

extern "C"
{
#include "MasterUI/feat.h"
extern uint8_t* MHO_BASE;
extern int G_cw, G_ch;  // canvas size in pixels
extern float G_ui[6];
extern unsigned G_cursor[2];  // color and shape set with /cursor
int cursor_name(uint64_t name, char* out, int size);
extern uint8_t* orig_update;
extern uint8_t* orig_pr;
extern void *imp_QueryPerformanceCounter, *imp_QueryPerformanceFrequency;
extern void *imp_PeekMessageW, *imp_CreateFileW, *imp_ReadFile, *imp_WriteFile, *imp_CloseHandle, *imp_GetModuleFileNameW;
extern const uint8_t* skill_blob;
extern const uint8_t* buff_blob;
extern const uint8_t* costume_blob;
extern int craft_ready, run_ready, sort_ready, bulk_ready;
extern uint64_t (*orig_send)(uint8_t*, uint8_t*);
uint64_t hook_send(uint8_t* conn, uint8_t* msg);

extern const uint8_t* loot_data;
extern uint64_t (*orig_spawn)(uint8_t*, uint64_t, uint64_t, uint64_t);
extern uint64_t (*orig_init)(uint8_t*, uint64_t, uint64_t, uint64_t);
extern uint64_t (*orig_reveal)(uint8_t*, uint64_t, uint64_t, uint64_t);
extern uint64_t (*orig_hl)(uint8_t*, uint64_t, uint64_t, uint64_t);
uint64_t hook_spawn(uint8_t* a, uint64_t b, uint64_t c, uint64_t d);
uint64_t hook_init(uint8_t* a, uint64_t b, uint64_t c, uint64_t d);
uint64_t hook_reveal(uint8_t* a, uint64_t b, uint64_t c, uint64_t d);
uint64_t hook_hl(uint8_t* a, uint64_t b, uint64_t c, uint64_t d);
extern uint64_t (*orig_edge)(uint8_t*, uint64_t, uint8_t*, uint64_t);
uint64_t hook_edge(uint8_t* a, uint64_t b, uint8_t* entity, uint64_t d);
int click_blocked(uint8_t* entity);
void filter_targets(uint8_t** vec);
int is_loot(const uint8_t* msg);
uint64_t handle_loot(void* mgr, const uint8_t* msg, uint8_t* out, void* client);
void loot_render(uint8_t* obj, uint8_t* canvas);
int loot_peek(void* msg, void* hwnd, unsigned lo, unsigned hi, unsigned remove);
int hk_peek(void* msg, void* hwnd, unsigned lo, unsigned hi, unsigned remove);
int is_ui(const uint8_t* msg);
uint64_t handle_ui(void* mgr, const uint8_t* msg, uint8_t* out, void* client);
void dps_update(uint8_t* meter, uint8_t* results);
long long dps_pr_msg(void* conn, void* ctx, uint8_t* msg);
void dps_render(uint8_t* obj, uint8_t* canvas);
void buff_note(uint8_t* cond);
void buff_hidden(uint8_t* cond);
void buff_clear(void);
}

namespace Tbue::MasterUI
{

namespace
{

// RVAs in the 1.52.0.1700 executable (image base 0x140000000).
constexpr uint64_t kChatCallSite = 0x1A950FF;   // call to the chat dispatcher
constexpr uint64_t kChatDispatch = 0x1AE3FF0;
constexpr uint64_t kPumpCall1 = 0x7D518C;       // call [PeekMessageW] in the game's message pump
constexpr uint64_t kPumpCall2 = 0x7D533F;
constexpr uint64_t kRenderCall = 0x135939E;     // call [rax+2D8h]: virtual PostRenderDraw
constexpr uint64_t kUpdateCallSite = 0x180AC60; // call to DamageMeter update
constexpr uint64_t kUpdateFunc = 0x1961CE0;
constexpr uint64_t kPrCallSite = 0x19B7294;     // call to handlePowerResultMessage
constexpr uint64_t kPrFunc = 0x19C6850;
constexpr uint64_t kClamp = 0x1961EBE;          // the meter's cap at the targets' health (17 bytes)
constexpr uint64_t kFlag = 0x1961D73;           // jz that skips targets that are not flagged (6 bytes)
// loot filter
constexpr uint64_t kLootSpawn = 0x1494700;      // item adapter methods
constexpr uint64_t kLootInit = 0x14926D0;
constexpr uint64_t kLootReveal = 0x1483C50;
constexpr uint64_t kLootHl = 0x1483BF0;
constexpr uint64_t kLootEdge = 0x1496E80;       // shows or updates the arrow at the edge of the screen for something outside it
constexpr uint64_t kInteract = 0x181C130;       // CAvatar::InteractOnClick
constexpr uint64_t kTargetsCall = 0x1818985;    // call to GetTargetedEntitiesUnderMouse
constexpr uint64_t kTargetsFunc = 0x18087D0;
// buff list: Condition::ShouldUpdateUI, asked by UIEvent_UpdateClientBuff (after its call at 0x195B63F) and UIEvent_RefreshClientBuffs (call at 0x19479F0)
constexpr uint64_t kShouldUpdateUI = 0x1A19910;
constexpr uint64_t kShouldRetUpdate = 0x195B644;
constexpr uint64_t kShouldRetRefresh = 0x19479F5;
constexpr uint64_t kShouldRetAdded = 0x145318A;  // a condition was added: buffs without an icon stop here
constexpr uint64_t kRefreshBuffs = 0x1947690;

using ChatDispatchFn = uint64_t __fastcall(void*, const uint8_t*, uint8_t*, void*, uintptr_t);
using UpdateFn = void __fastcall(uint8_t*, uint8_t*);
using PrFn = long long __fastcall(void*, void*, uint8_t*);
using PeekMessageWFn = BOOL WINAPI(LPMSG, HWND, UINT, UINT, UINT);

using ShouldFn = uint8_t __fastcall(uint8_t*);
using RefreshFn = void __fastcall(void*);
ShouldFn* g_shouldOriginal = nullptr;
RefreshFn* g_refreshOriginal = nullptr;
ChatDispatchFn* g_chatOriginal = nullptr;
UpdateFn* g_updateOriginal = nullptr;
PrFn* g_prOriginal = nullptr;
PeekMessageWFn* g_peekOriginal = nullptr;

// Jarvis shrinks the UI to 1080 lines when the picture is taller; the plugin works the same scale out from the canvas height.
float ViewportScale() { return G_ch > 1080 ? 1080.0f / static_cast<float>(G_ch) : 1.0f; }

uint64_t __fastcall ChatHook(void* mgr, const uint8_t* msg, uint8_t* out, void* client, uintptr_t key)
{
    if ((key & 0xff) == 13 && msg)
    {
        if (is_loot(msg)) return handle_loot(mgr, msg, out, client);
        if (is_ui(msg)) return handle_ui(mgr, msg, out, client);
    }
    return g_chatOriginal(mgr, msg, out, client, key);
}

uint8_t __fastcall ShouldUpdateHook(uint8_t* cond)
{
    uint8_t result = g_shouldOriginal(cond);
    uintptr_t ret = reinterpret_cast<uintptr_t>(_ReturnAddress()) - reinterpret_cast<uintptr_t>(MHO_BASE);
    if (result) { if (ret == kShouldRetUpdate || ret == kShouldRetRefresh) buff_note(cond); }
    else if (ret == kShouldRetAdded || ret == kShouldRetRefresh) buff_hidden(cond);
    return result;
}

void __fastcall RefreshBuffsHook(void* self)
{
    buff_clear();
    g_refreshOriginal(self);
}

void __fastcall UpdateHook(uint8_t* meter, uint8_t* results)
{
    // Only the DamageMeter call site counts; any other caller gets the game's own code.
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) != reinterpret_cast<uintptr_t>(MHO_BASE) + kUpdateCallSite + 5)
    {
        g_updateOriginal(meter, results);
        return;
    }
    dps_update(meter, results);
}

long long __fastcall PrHook(void* conn, void* ctx, uint8_t* msg)
{
    return dps_pr_msg(conn, ctx, msg);
}

// The game hands us the mouse in window pixels, while the panels are laid out in canvas pixels (the two differ when the render
// size is not the window size, e.g. a 4K canvas in a DPI-scaled window). The patch code sees the scaled position; a message it
// does not swallow goes back to the game with its original position.
// Stands in for GetModuleFileNameW in the C parts, which cut the name at its last backslash: their files go to the plugin's data folder.
DWORD WINAPI DataFileName(HMODULE, wchar_t* out, DWORD size)
{
    const wchar_t* folder = DataFolder();
    const size_t length = wcslen(folder);
    if (length == 0 || length >= size)
        return 0;

    std::memcpy(out, folder, (length + 1) * sizeof(wchar_t));
    return static_cast<DWORD>(length);
}

static LPARAM g_origLParam = 0;
static bool g_lparamScaled = false;
BOOL WINAPI PeekScaled(LPMSG msg, HWND hwnd, UINT lo, UINT hi, UINT remove)
{
    const BOOL r = g_peekOriginal(msg, hwnd, lo, hi, remove);
    g_lparamScaled = false;
    if (r && (remove & PM_REMOVE) && msg->message >= WM_MOUSEMOVE && msg->message <= WM_MBUTTONDBLCLK && G_cw > 0 && G_ch > 0)
    {
        RECT rc;
        if (msg->hwnd && GetClientRect(msg->hwnd, &rc) && rc.right > 0 && rc.bottom > 0 && (rc.right != G_cw || rc.bottom != G_ch))
        {
            g_origLParam = msg->lParam;
            const int x = static_cast<short>(LOWORD(msg->lParam)), y = static_cast<short>(HIWORD(msg->lParam));
            const int sx = static_cast<int>(static_cast<long long>(x) * G_cw / rc.right);
            const int sy = static_cast<int>(static_cast<long long>(y) * G_ch / rc.bottom);
            msg->lParam = MAKELPARAM(static_cast<WORD>(static_cast<short>(sx)), static_cast<WORD>(static_cast<short>(sy)));
            g_lparamScaled = true;
        }
    }
    return r;
}

// Ctrl+V: sends the first line of the clipboard text to the focused window as typed characters (at most 250).
void PasteClipboard(HWND target)
{
    if (!target || !OpenClipboard(target)) return;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h)
    {
        const wchar_t* text = static_cast<const wchar_t*>(GlobalLock(h));
        if (text)
        {
            for (int i = 0; text[i] && i < 250; i++)
            {
                const wchar_t c = text[i];
                if (c == L'\r' || c == L'\n') break;
                if (c < 0x20) continue;
                PostMessageW(target, WM_CHAR, c, 1);
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
}

BOOL WINAPI PeekHook(LPMSG msg, HWND hwnd, UINT lo, UINT hi, UINT remove)
{
    const uintptr_t caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
    const uintptr_t base = reinterpret_cast<uintptr_t>(MHO_BASE);
    if (caller != base + kPumpCall1 + 6 && caller != base + kPumpCall2 + 6)
        return g_peekOriginal(msg, hwnd, lo, hi, remove);

    // The patch's code reads the UI scale the game applies; Jarvis owns the scaling now.
    const float scale = ViewportScale();
    G_ui[2] = G_ui[3] = (scale > 0.05f && scale <= 1.0f) ? scale : 1.0f;
    g_lparamScaled = false;
    const BOOL r = loot_peek(msg, hwnd, lo, hi, remove);  // loot_peek runs the meter/panel code first (hk_peek), then the loot panel
    if (r && (remove & PM_REMOVE) && msg->message == WM_KEYDOWN && msg->wParam == 'V' && !(msg->lParam & 0x40000000) &&
        (GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000))
    {
        PasteClipboard(msg->hwnd);  // the game's text boxes have no paste: type the clipboard text into them
        msg->message = 0;
        g_lparamScaled = false;
        return r;
    }
    if (g_lparamScaled && r && msg->message != 0)
        msg->lParam = g_origLParam;  // not swallowed: the game gets the position it expects
    g_lparamScaled = false;
    return r;
}

// Executable memory within reach of a rel32 call from the game image.
uint8_t* AllocateNear(size_t size)
{
    const uintptr_t base = reinterpret_cast<uintptr_t>(MHO_BASE);
    for (uintptr_t distance = 0x4000000; distance < 0x70000000; distance += 0x10000)
        if (void* memory = VirtualAlloc(reinterpret_cast<void*>(base + distance), size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE))
            return static_cast<uint8_t*>(memory);
    return nullptr;
}

// Replaces the instruction at rva (5 bytes or more) with a call to the thunk.
void PatchCall(Feature& feature, uint64_t rva, const uint8_t* thunk, const uint8_t* expected, size_t size)
{
    const int64_t distance = reinterpret_cast<int64_t>(thunk) - reinterpret_cast<int64_t>(MHO_BASE + rva + 5);
    if (distance > INT32_MAX || distance < INT32_MIN) { feature.Fail("no memory near the game"); return; }
    uint8_t patch[16];
    std::memset(patch, 0x90, sizeof(patch));
    patch[0] = 0xE8;
    const int32_t distance32 = static_cast<int32_t>(distance);
    std::memcpy(patch + 1, &distance32, sizeof(distance32));
    feature.Patch(rva, expected, patch, size);
}

// The meter and panels draw from the game's own render call: replace "call [rax+2D8h]" with a call to dps_render, which
// makes that virtual call itself and then draws.
void SetupRenderPatch(Feature& feature)
{
    static const uint8_t expected[] = { 0xFF, 0x90, 0xD8, 0x02, 0x00, 0x00 };
    uint8_t* thunk = AllocateNear(32);
    if (!thunk) { feature.Fail("no memory near the game"); return; }
    thunk[0] = 0xFF; thunk[1] = 0x25; thunk[2] = thunk[3] = thunk[4] = thunk[5] = 0;  // jmp [rip+0]
    const uint64_t target = reinterpret_cast<uint64_t>(&loot_render);  // runs dps_render (the game's call + meter), then the loot panel
    std::memcpy(thunk + 6, &target, sizeof(target));

    PatchCall(feature, kRenderCall, thunk, expected, sizeof(expected));
}

// Drops the loot filter hides must not be clicked: ask first, otherwise run the game's own code.
using InteractFn = uint64_t __fastcall(void*, uint8_t*, uint64_t, uint64_t);
InteractFn* g_interactOriginal = nullptr;
uint64_t __fastcall InteractHook(void* avatar, uint8_t* entity, uint64_t id, uint64_t flag)
{
    if (click_blocked(entity)) return 0;
    return g_interactOriginal(avatar, entity, id, flag);
}

uint64_t __fastcall SpawnHook(uint8_t* a, uint64_t b, uint64_t c, uint64_t d) { return hook_spawn(a, b, c, d); }
uint64_t __fastcall InitHook(uint8_t* a, uint64_t b, uint64_t c, uint64_t d) { return hook_init(a, b, c, d); }
uint64_t __fastcall RevealHook(uint8_t* a, uint64_t b, uint64_t c, uint64_t d) { return hook_reveal(a, b, c, d); }
uint64_t __fastcall HlHook(uint8_t* a, uint64_t b, uint64_t c, uint64_t d) { return hook_hl(a, b, c, d); }
uint64_t __fastcall EdgeHook(uint8_t* a, uint64_t b, uint8_t* entity, uint64_t d) { return hook_edge(a, b, entity, d); }

// The mouse-target function calls GetTargetedEntitiesUnderMouse; after it returns, drop the entries the filter hides from the
// result list (kept in the caller's frame, [rsp+40h] there).
void SetupTargetsPatch(Feature& feature)
{
    if (!feature.ExpectCall(kTargetsCall, kTargetsFunc)) return;
    uint8_t call[5];
    std::memcpy(call, MHO_BASE + kTargetsCall, sizeof(call));

    // The game function takes stack arguments, so the thunk must not move rsp: it only swaps the return address for its own
    // stub (the real one is kept in g_targetsRet), tail-jumps to the game function, and the stub filters the list on return.
    static uint64_t g_targetsRet = 0;
    uint8_t* thunk = AllocateNear(128);
    if (!thunk) { feature.Fail("no memory near the game"); return; }
    const uint64_t orig = reinterpret_cast<uint64_t>(MHO_BASE) + kTargetsFunc;
    const uint64_t filt = reinterpret_cast<uint64_t>(&filter_targets);
    const uint64_t saved = reinterpret_cast<uint64_t>(&g_targetsRet);
    const uint64_t after = reinterpret_cast<uint64_t>(thunk) + 43;
    uint8_t code[] = {
        0x49, 0xBB, 0, 0, 0, 0, 0, 0, 0, 0,              // 0:  mov r11, &g_targetsRet
        0x48, 0x8B, 0x04, 0x24,                          // 10: mov rax, [rsp]
        0x49, 0x89, 0x03,                                // 14: mov [r11], rax
        0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0,              // 17: mov rax, after
        0x48, 0x89, 0x04, 0x24,                          // 27: mov [rsp], rax
        0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0,              // 31: mov rax, GetTargetedEntitiesUnderMouse
        0xFF, 0xE0,                                      // 41: jmp rax
        // after: (offset 43) rsp is the caller's rsp again, 16-byte aligned
        0x48, 0x83, 0xEC, 0x30,                          // 43: sub rsp, 30h
        0x48, 0x89, 0x44, 0x24, 0x28,                    // 47: mov [rsp+28h], rax
        0x48, 0x8D, 0x4C, 0x24, 0x70,                    // 52: lea rcx, [rsp+70h]   (caller's [rsp+40h])
        0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0,              // 57: mov rax, filter_targets
        0xFF, 0xD0,                                      // 67: call rax
        0x48, 0x8B, 0x44, 0x24, 0x28,                    // 69: mov rax, [rsp+28h]
        0x48, 0x83, 0xC4, 0x30,                          // 74: add rsp, 30h
        0x49, 0xBB, 0, 0, 0, 0, 0, 0, 0, 0,              // 78: mov r11, &g_targetsRet
        0x41, 0xFF, 0x23 };                              // 88: jmp [r11]
    std::memcpy(code + 2, &saved, 8);
    std::memcpy(code + 19, &after, 8);
    std::memcpy(code + 33, &orig, 8);
    std::memcpy(code + 59, &filt, 8);
    std::memcpy(code + 80, &saved, 8);
    std::memcpy(thunk, code, sizeof(code));

    PatchCall(feature, kTargetsCall, thunk, call, sizeof(call));
}

// ---- bigger mouse cursor ---------------------------------------------------------------------------------------------
// The game builds its cursor from a texture at the texture's own size. Its cursor function looks the texture up in a map of
// finished cursors and, on a miss, calls CreateIconIndirect. We make that icon larger (UI scale, or /cursor), and treat a
// cursor made for another size as missing so the game builds it again.
constexpr uint64_t kCurFind = 0x1322DD0;
constexpr uint64_t kCurFindRet = 0x1325818;     // after the game's call to the lookup
constexpr uint64_t kCurMakeRet = 0x1325D15;     // after the game's call to CreateIconIndirect

using CurFindFn = void** __fastcall(void*, uint64_t);
using CreateIconIndirectFn = HICON WINAPI(PICONINFO);
CurFindFn* g_curFindOriginal = nullptr;
CreateIconIndirectFn* g_createIconOriginal = nullptr;

struct CurEnt { uint64_t key; void* cur; float inv; unsigned color, shape; };
constexpr int kNumCur = 28;
CurEnt g_cur[kNumCur];
uint64_t g_curLast = 0;

float CursorInv()
{
    const float s = G_ui[5];  // /cursor
    if (s >= 1.0f && s <= 4.0f) return 1.0f / s;
    const float f = ViewportScale();
    return (!(f > 0.0f) || f > 0.99f) ? 1.0f : f;
}

// src: w x h BGRA; dst: W x H BGRA. A source pixel counts as solid when its alpha is not 0; the new alpha is how much of the sample is solid.
void Resample(const uint8_t* src, int w, int h, uint32_t* dst, int W, int H)
{
    const float sx = static_cast<float>(w) / W, sy = static_cast<float>(h) / H;
    for (int Y = 0; Y < H; Y++)
    {
        float v = (Y + 0.5f) * sy - 0.5f;
        if (v < 0.0f) v = 0.0f;
        int y0 = static_cast<int>(v);
        if (y0 > h - 1) y0 = h - 1;
        const int y1 = y0 + 1 < h ? y0 + 1 : y0;
        float fy = v - y0;
        if (fy > 1.0f) fy = 1.0f;
        for (int X = 0; X < W; X++)
        {
            float u = (X + 0.5f) * sx - 0.5f;
            if (u < 0.0f) u = 0.0f;
            int x0 = static_cast<int>(u);
            if (x0 > w - 1) x0 = w - 1;
            const int x1 = x0 + 1 < w ? x0 + 1 : x0;
            float fx = u - x0;
            if (fx > 1.0f) fx = 1.0f;
            float a = 0, b = 0, g = 0, r = 0;
            for (int k = 0; k < 4; k++)
            {
                const uint8_t* p = src + 4 * ((k & 2 ? y1 : y0) * w + (k & 1 ? x1 : x0));
                const float wt = (k & 1 ? fx : 1.0f - fx) * (k & 2 ? fy : 1.0f - fy);
                if (p[3]) { a += wt; b += wt * p[0]; g += wt * p[1]; r += wt * p[2]; }
            }
            uint32_t out = 0;
            if (a > 0.004f)
            {
                uint32_t A = static_cast<uint32_t>(a * 255.0f + 0.5f), B = static_cast<uint32_t>(b / a + 0.5f);
                uint32_t Gn = static_cast<uint32_t>(g / a + 0.5f), R = static_cast<uint32_t>(r / a + 0.5f);
                if (A > 255) A = 255;
                if (B > 255) B = 255;
                if (Gn > 255) Gn = 255;
                if (R > 255) R = 255;
                out = A << 24 | R << 16 | Gn << 8 | B;
            }
            dst[Y * W + X] = out;
        }
    }
}

// How far a point is from the edge of a cursor shape, below 0 inside. The point and the result are parts of the cursor's size.
float ShapeDistance(int shape, float x, float y)
{
    const auto polygon = [x, y](const float (*p)[2], int n)
    {
        float best = 9.0f;
        bool inside = false;
        for (int i = 0, j = n - 1; i < n; j = i++)
        {
            const float ex = p[j][0] - p[i][0], ey = p[j][1] - p[i][1], wx = x - p[i][0], wy = y - p[i][1];
            const float t = std::clamp((wx * ex + wy * ey) / (ex * ex + ey * ey), 0.0f, 1.0f);
            best = (std::min)(best, std::hypot(wx - ex * t, wy - ey * t));
            if ((p[i][1] > y) != (p[j][1] > y) && x < ex * (y - p[i][1]) / ey + p[i][0]) inside = !inside;
        }
        return inside ? -best : best;
    };
    const float ax = std::fabs(x - 0.5f), ay = std::fabs(y - 0.5f), r = std::hypot(ax, ay);
    const auto bars = [ax, ay](float from, float to, float half)  // the four arms of a cross
    {
        const float along = (std::max)(ax, ay), across = (std::min)(ax, ay);
        return (std::max)((std::max)(from - along, along - to), across - half);
    };
    static const float arrow[][2] = { { 0.06f, 0.05f }, { 0.06f, 0.77f }, { 0.23f, 0.61f }, { 0.35f, 0.89f }, { 0.47f, 0.84f }, { 0.35f, 0.57f }, { 0.58f, 0.57f } };
    static const float dart[][2] = { { 0.05f, 0.05f }, { 0.33f, 0.80f }, { 0.43f, 0.43f }, { 0.80f, 0.33f } };
    switch (shape)
    {
    case 1: return polygon(arrow, 7);
    case 2: return polygon(dart, 4);
    case 3: return bars(0.10f, 0.42f, 0.035f);
    case 4: return std::fabs(r - 0.33f) - 0.045f;
    case 5: return r - 0.15f;
    default: return (std::min)((std::min)(std::fabs(r - 0.27f) - 0.03f, bars(0.20f, 0.44f, 0.03f)), r - 0.05f);
    }
}

constexpr float kShapeSize = 0.65f;  // part of the game's 64 pixel picture that a shape uses

// A shape in one color with a dark edge (a light one around dark colors).
void DrawShape(int shape, unsigned color, uint32_t* dst, int W, int H)
{
    const float size = (std::min)(W, H) * kShapeSize;
    const float edge = (std::max)(1.3f, size * 0.035f);
    const float R = static_cast<float>(color >> 16 & 255), G = static_cast<float>(color >> 8 & 255), B = static_cast<float>(color & 255);
    const float border = R * 0.3f + G * 0.59f + B * 0.11f < 70.0f ? 235.0f : 12.0f;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
        {
            const float d = ShapeDistance(shape, (x + 0.5f) / size, (y + 0.5f) / size) * size;
            const float a = std::clamp(0.5f + edge - d, 0.0f, 1.0f), f = std::clamp(0.5f - d, 0.0f, 1.0f);
            const auto mix = [f, border](float c) { return static_cast<uint32_t>(border + (c - border) * f + 0.5f); };
            const uint32_t A = static_cast<uint32_t>(a * 255.0f + 0.5f);
            dst[y * W + x] = A ? A << 24 | mix(R) << 16 | mix(G) << 8 | mix(B) : 0;
        }
}

// The game's picture in one color: the brightness of each pixel stays.
void Tint(uint32_t* px, int count, unsigned color)
{
    for (int i = 0; i < count; i++)
    {
        const uint32_t p = px[i];
        const uint32_t v = (std::max)({ p >> 16 & 255, p >> 8 & 255, p & 255 });
        px[i] = (p & 0xFF000000) | (color >> 16 & 255) * v / 255 << 16 | (color >> 8 & 255) * v / 255 << 8 | (color & 255) * v / 255;
    }
}

// shape 0 keeps the game's picture, tint 0 its colors
HICON MakeIcon(const ICONINFO* ii, float s, unsigned tint, unsigned shape)
{
    if (!ii->hbmColor || !ii->hbmMask) return nullptr;
    BITMAP bm{};
    if (!GetObjectW(ii->hbmColor, sizeof(bm), &bm)) return nullptr;
    const int w = bm.bmWidth, h = bm.bmHeight;
    if (w < 1 || h < 1 || w > 256 || h > 256) return nullptr;
    const int W = static_cast<int>(w * s + 0.5f), H = static_cast<int>(h * s + 0.5f);
    if (W < 1 || H < 1 || W > 512 || H > 512) return nullptr;

    // Read the game's own bitmaps: colour for the pixels, the mask for which of them are solid.
    std::vector<uint8_t> px(static_cast<size_t>(w) * h * 4);
    const int maskStride = ((w + 31) / 32) * 4;
    std::vector<uint8_t> mask(static_cast<size_t>(maskStride) * h);
    HDC dc = GetDC(nullptr);
    if (!dc) return nullptr;
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    const int gotColor = GetDIBits(dc, ii->hbmColor, 0, h, px.data(), &bi, DIB_RGB_COLORS);

    struct { BITMAPINFOHEADER hdr; RGBQUAD pal[2]; } mi{};
    mi.hdr.biSize = sizeof(BITMAPINFOHEADER);
    mi.hdr.biWidth = w;
    mi.hdr.biHeight = -h;
    mi.hdr.biPlanes = 1;
    mi.hdr.biBitCount = 1;
    mi.hdr.biCompression = BI_RGB;
    mi.pal[1] = { 255, 255, 255, 0 };
    const int gotMask = GetDIBits(dc, ii->hbmMask, 0, h, mask.data(), reinterpret_cast<BITMAPINFO*>(&mi), DIB_RGB_COLORS);
    ReleaseDC(nullptr, dc);
    if (gotColor != h || gotMask != h) return nullptr;

    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
        {
            const bool transparent = (mask[static_cast<size_t>(y) * maskStride + (x >> 3)] >> (7 - (x & 7))) & 1;
            px[(static_cast<size_t>(y) * w + x) * 4 + 3] = transparent ? 0 : 255;
        }

    BITMAPINFO di{};
    di.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    di.bmiHeader.biWidth = W;
    di.bmiHeader.biHeight = -H;
    di.bmiHeader.biPlanes = 1;
    di.bmiHeader.biBitCount = 32;
    di.bmiHeader.biCompression = BI_RGB;
    uint32_t* bits = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &di, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits), nullptr, 0);
    if (!color || !bits) { if (color) DeleteObject(color); return nullptr; }
    if (shape) DrawShape(static_cast<int>(shape), tint ? tint : 0xFFFFFF, bits, W, H);
    else
    {
        Resample(px.data(), w, h, bits, W, H);
        if (tint) Tint(bits, W * H, tint);
    }

    const int stride = ((W + 15) >> 4) << 1;
    std::vector<uint8_t> nm(static_cast<size_t>(stride) * H, 0);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (!(bits[y * W + x] >> 24)) nm[static_cast<size_t>(y) * stride + (x >> 3)] |= static_cast<uint8_t>(0x80 >> (x & 7));
    HBITMAP newMask = CreateBitmap(W, H, 1, 1, nm.data());
    HICON icon = nullptr;
    if (newMask)
    {
        ICONINFO n{};
        n.fIcon = ii->fIcon;
        n.hbmMask = newMask;
        n.hbmColor = color;
        n.xHotspot = static_cast<DWORD>(ii->xHotspot * s + 0.5f);
        n.yHotspot = static_cast<DWORD>(ii->yHotspot * s + 0.5f);
        if (shape)
        {
            const float at = (std::min)(W, H) * kShapeSize * (shape <= 2 ? 0.05f : 0.5f);  // the tip of the arrows, the middle of the rest
            n.xHotspot = n.yHotspot = static_cast<DWORD>(at);
        }
        if (n.xHotspot > static_cast<DWORD>(W - 1)) n.xHotspot = W - 1;
        if (n.yHotspot > static_cast<DWORD>(H - 1)) n.yHotspot = H - 1;
        icon = g_createIconOriginal(&n);
        DeleteObject(newMask);
    }
    DeleteObject(color);
    return icon;
}

HICON WINAPI CreateIconIndirectHook(PICONINFO ii)
{
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) != reinterpret_cast<uintptr_t>(MHO_BASE) + kCurMakeRet)
        return g_createIconOriginal(ii);

    const float inv = CursorInv();
    HICON cur = nullptr;
    // Color and shape are for the normal and the attack cursor. The others (talk, buy, pick up ...) tell the player something.
    unsigned color = G_cursor[0], shape = G_cursor[1];
    if (color || shape)
    {
        char name[160];
        cursor_name(g_curLast, name, sizeof(name));
        const char* leaf = std::strrchr(name, '.');
        if (!leaf || (_stricmp(leaf, ".Cursor_Default") != 0 && _stricmp(leaf, ".Cursor_Attack") != 0)) color = shape = 0;
    }
    if (ii && (inv != 1.0f || color || shape)) cur = MakeIcon(ii, 1.0f / inv, color, shape);
    if (!cur) cur = g_createIconOriginal(ii);
    if (cur)  // remember which UI size this texture's cursor was made for
    {
        int at = -1;
        for (int i = 0; i < kNumCur; i++)
        {
            if (g_cur[i].cur && g_cur[i].key == g_curLast) { at = i; break; }
            if (!g_cur[i].cur && at < 0) at = i;
        }
        if (at >= 0) g_cur[at] = { g_curLast, cur, inv, G_cursor[0], G_cursor[1] };
    }
    return cur;
}

void** __fastcall CurFindHook(void* map, uint64_t key)
{
    void** v = g_curFindOriginal(map, key);
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) != reinterpret_cast<uintptr_t>(MHO_BASE) + kCurFindRet)
        return v;
    g_curLast = key;
    if (!v) return v;
    const float inv = CursorInv();
    for (int i = 0; i < kNumCur; i++)
        if (g_cur[i].cur && g_cur[i].key == key)
        {
            if (g_cur[i].inv != inv || g_cur[i].color != G_cursor[0] || g_cur[i].shape != G_cursor[1]) return nullptr;  // made for another size or look: the game makes it again
            *v = g_cur[i].cur;
            return v;
        }
    return v;
}

const uint8_t* LoadBlob(const wchar_t* name)
{
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&LoadBlob), &self))
        return nullptr;
    HRSRC found = FindResourceW(self, name, reinterpret_cast<LPCWSTR>(RT_RCDATA));
    if (!found) return nullptr;
    HGLOBAL loaded = LoadResource(self, found);
    return loaded ? static_cast<const uint8_t*>(LockResource(loaded)) : nullptr;
}

}  // namespace

// Meter, panels, chat commands and everything the other parts draw with.
void SetupCore(Feature& feature)
{
    MHO_BASE = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    MHO_OFF = 0;
    skill_blob = LoadBlob(L"MASTER_SKILLS");
    loot_data = LoadBlob(L"MASTER_LOOT");
    buff_blob = LoadBlob(L"MASTER_BUFF");  // the buff list works without it
    if (!skill_blob || !loot_data) { feature.Fail("data resources missing"); return; }

    static const uint8_t peekCall[] = { 0xFF, 0x15 };
    if (!feature.ExpectCall(kChatCallSite, kChatDispatch) || !feature.ExpectCall(kUpdateCallSite, kUpdateFunc) || !feature.ExpectCall(kPrCallSite, kPrFunc) ||
        !feature.Expect(kPumpCall1, peekCall, sizeof(peekCall)) || !feature.Expect(kPumpCall2, peekCall, sizeof(peekCall)))
        return;

    imp_QueryPerformanceCounter = reinterpret_cast<void*>(&QueryPerformanceCounter);
    imp_QueryPerformanceFrequency = reinterpret_cast<void*>(&QueryPerformanceFrequency);
    imp_CreateFileW = reinterpret_cast<void*>(&CreateFileW);
    imp_ReadFile = reinterpret_cast<void*>(&ReadFile);
    imp_WriteFile = reinterpret_cast<void*>(&WriteFile);
    imp_CloseHandle = reinterpret_cast<void*>(&CloseHandle);
    imp_GetModuleFileNameW = reinterpret_cast<void*>(&DataFileName);
    imp_PeekMessageW = reinterpret_cast<void*>(&PeekScaled);

    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    void* peek = user32 ? reinterpret_cast<void*>(GetProcAddress(user32, "PeekMessageW")) : nullptr;
    feature.Hook(peek, &PeekHook, &g_peekOriginal);
    feature.Hook(Api()->GetPointer(kChatDispatch), &ChatHook, &g_chatOriginal);
    feature.Hook(Api()->GetPointer(kUpdateFunc), &UpdateHook, &g_updateOriginal);
    feature.Hook(Api()->GetPointer(kPrFunc), &PrHook, &g_prOriginal);
    orig_update = reinterpret_cast<uint8_t*>(g_updateOriginal);
    orig_pr = reinterpret_cast<uint8_t*>(g_prOriginal);

    // The meter counts every hit as shown, and every hostile target.
    static const uint8_t clampOld[] = { 0x48, 0x8B, 0x4B, 0x60, 0x48, 0x39, 0x4B, 0x68, 0x48, 0x0F, 0x4E, 0x4B, 0x68, 0x48, 0x89, 0x4B, 0x68 };
    uint8_t clampNew[sizeof(clampOld)];
    std::memset(clampNew, 0x90, sizeof(clampNew));
    static const uint8_t flagOld[] = { 0x0F, 0x84, 0xB8, 0x02, 0x00, 0x00 };
    static const uint8_t flagNew[] = { 0x66, 0x0F, 0x1F, 0x44, 0x00, 0x00 };
    feature.Patch(kClamp, clampOld, clampNew, sizeof(clampOld));
    feature.Patch(kFlag, flagOld, flagNew, sizeof(flagOld));
    SetupRenderPatch(feature);
}

void SetupLootFilter(Feature& feature)
{
    static const uint8_t interactStart[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18 };
    static const uint8_t getCurrent[] = { 0x48, 0x8B, 0x05, 0xB9, 0x87, 0x89, 0x01, 0xC3 };
    static const uint8_t playerAvatar[] = { 0x48, 0x3B, 0x91, 0x58, 0x08, 0x00, 0x00 };
    static const uint8_t edgeStart[] = { 0x4C, 0x89, 0x4C, 0x24, 0x20, 0x55, 0x53, 0x56 };
    if (!feature.Expect(kInteract, interactStart, sizeof(interactStart)) || !feature.Expect(0x13B3EA0, getCurrent, sizeof(getCurrent)) ||
        !feature.Expect(0x17BC11A, playerAvatar, sizeof(playerAvatar)) || !feature.Expect(kLootEdge, edgeStart, sizeof(edgeStart)))
        return;

    feature.Hook(Api()->GetPointer(kLootSpawn), &SpawnHook, &orig_spawn);
    feature.Hook(Api()->GetPointer(kLootInit), &InitHook, &orig_init);
    feature.Hook(Api()->GetPointer(kLootReveal), &RevealHook, &orig_reveal);
    feature.Hook(Api()->GetPointer(kLootHl), &HlHook, &orig_hl);
    feature.Hook(Api()->GetPointer(kLootEdge), &EdgeHook, &orig_edge);
    feature.Hook(Api()->GetPointer(kInteract), &InteractHook, &g_interactOriginal);
    SetupTargetsPatch(feature);
}

void SetupBuffList(Feature& feature)
{
    static const uint8_t shouldStart[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20 };
    static const uint8_t refreshStart[] = { 0x48, 0x89, 0x4C, 0x24, 0x08, 0x55, 0x53, 0x56, 0x41, 0x54, 0x41, 0x56 };
    if (!feature.Expect(kShouldUpdateUI, shouldStart, sizeof(shouldStart)) || !feature.Expect(kRefreshBuffs, refreshStart, sizeof(refreshStart)))
        return;

    static const uint8_t loadStart[] = { 0x48, 0x8B, 0xC4, 0x4C, 0x89, 0x48, 0x20, 0x4C, 0x89, 0x40, 0x18 };  // StaticLoadObject, for the icons
    if (!feature.Expect(0x7B7710, loadStart, sizeof(loadStart))) return;

    feature.Hook(Api()->GetPointer(kShouldUpdateUI), &ShouldUpdateHook, &g_shouldOriginal);
    feature.Hook(Api()->GetPointer(kRefreshBuffs), &RefreshBuffsHook, &g_refreshOriginal);
}

void SetupCursor(Feature& feature)
{
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    void* createIcon = user32 ? reinterpret_cast<void*>(GetProcAddress(user32, "CreateIconIndirect")) : nullptr;
    feature.Hook(createIcon, &CreateIconIndirectHook, &g_createIconOriginal);
    feature.Hook(Api()->GetPointer(kCurFind), &CurFindHook, &g_curFindOriginal);
}

// The closet draws and takes clicks through the core and hooks nothing itself; it only runs once its data is set.
void SetupCloset(Feature& feature)
{
    static const uint8_t unlocked[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x89, 0x54, 0x24, 0x30 };       // Player::HasCostumeUnlocked
    static const uint8_t change[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x60 };  // sends the costume change
    static const uint8_t changeRef[] = { 0x48, 0x8B, 0x46, 0x08, 0x83, 0xC9, 0x02 };                                               // the costume is read at +8
    static const uint8_t current[] = { 0x49, 0xB8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xE0, 0x19 };                               // the CostumeCurrent property
    static const uint8_t loadStart[] = { 0x48, 0x8B, 0xC4, 0x4C, 0x89, 0x48, 0x20, 0x4C, 0x89, 0x40, 0x18 };                       // StaticLoadObject, for the pictures
    if (!feature.Expect(0x17ACD50, unlocked, sizeof(unlocked)) || !feature.Expect(0x1835A80, change, sizeof(change)) ||
        !feature.Expect(0x1835B3F, changeRef, sizeof(changeRef)) || !feature.Expect(0x179DDA4, current, sizeof(current)) ||
        !feature.Expect(0x7B7710, loadStart, sizeof(loadStart)))
        return;

    costume_blob = LoadBlob(L"MASTER_COSTUMES");
    if (!costume_blob) feature.Fail("data resource missing");
}

// The amount box of the crafting window. The game's craft message gets the amount on its way out.
void SetupCraft(Feature& feature)
{
    static const uint8_t send[] = { 0x4C, 0x8B, 0xC2, 0x8B, 0x51, 0x08, 0x48, 0x8B, 0x49, 0x60, 0x45, 0x33, 0xC9, 0xE9 };  // sends a message to the server
    static const uint8_t grow[] = { 0x89, 0x54, 0x24, 0x10, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0x41, 0x0C };              // RepeatedField<uint64>::Reserve
    if (!feature.Expect(0x19B4110, send, sizeof(send)) || !feature.Expect(0x5FB0C0, grow, sizeof(grow)) ||
        !feature.ExpectCall(0x180F423, 0x5FB0C0) || !feature.ExpectCall(0x180F462, 0x19B4110))  // where the game fills and sends a craft
        return;

    feature.Hook(MHO_BASE + 0x19B4110, &hook_send, &orig_send);
    craft_ready = 1;
}

// The "Click to run" list in the F6 window sends its commands through the game's chat.
void SetupRun(Feature& feature)
{
    static const uint8_t chatClient[] = { 0x48, 0x83, 0xEC, 0x28, 0xE8, 0x27, 0x07, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x0C, 0x48, 0x8B, 0x80, 0xA8 };  // ClientGame::GetChatClient
    static const uint8_t send[] = { 0x44, 0x8B, 0x41, 0x10, 0x45, 0x33, 0xC9, 0xE9 };                                                                  // ChatClient::SendChatMessage
    if (!feature.Expect(0x17538A0, chatClient, sizeof(chatClient)) || !feature.Expect(0x1A99210, send, sizeof(send))) return;
    run_ready = 1;
}

// The SORT button of the hero window sorts the bag with the function the stash window uses.
void SetupSort(Feature& feature)
{
    static const uint8_t sorter[] = { 0x40, 0x53, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x68, 0x48, 0x89, 0x11 };      // InventorySorter
    static const uint8_t order[] = { 0x48, 0x8B, 0x51, 0x20, 0x4C, 0x8B, 0x49, 0x10, 0x48, 0x8B, 0x49, 0x18 };                // its Sort
    static const uint8_t move[] = { 0x44, 0x88, 0x4C, 0x24, 0x20, 0x48, 0x89, 0x54, 0x24, 0x10, 0x48, 0x89, 0x4C, 0x24, 0x08 };  // CPlayer::RequestItemMove
    if (!feature.Expect(0x177AF80, sorter, sizeof(sorter)) || !feature.Expect(0x17CC870, order, sizeof(order)) || !feature.Expect(0x182CE10, move, sizeof(move)) ||
        !feature.ExpectCall(0x183374E, 0x177AF80) || !feature.ExpectCall(0x18337DF, 0x177AF20) || !feature.ExpectCall(0x1833805, 0x58FEA0)) return;
    sort_ready = 1;
}

// SELL ALL and DONATE ALL in the vendor window use the game's own functions for one item; the bag is read as the sort reads it.
void SetupBulk(Feature& feature)
{
    static const uint8_t can[] = { 0x48, 0x89, 0x6C, 0x24, 0x18, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B, 0xF1 };   // CPlayer::CanSellItemToVendor, CanDonateItemToVendor
    static const uint8_t sell[] = { 0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x6C, 0x24, 0x20, 0x57, 0x41, 0x56, 0x41, 0x57 };        // CPlayer::SellItemToVendor
    static const uint8_t donate[] = { 0x40, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x57, 0x48, 0x81, 0xEC, 0xC0 };                  // CPlayer::DonateItemToVendor
    if (!sort_ready) { feature.Fail("needs bag sorting"); return; }
    if (!feature.Expect(0x17DFA40, can, sizeof(can)) || !feature.Expect(0x17DF400, can, sizeof(can)) || !feature.Expect(0x1830000, sell, sizeof(sell)) ||
        !feature.Expect(0x1810E60, donate, sizeof(donate)) || !feature.ExpectCall(0x1830071, 0x17DFA40) || !feature.ExpectCall(0x1810EE6, 0x17DF400)) return;
    bulk_ready = 1;
}

// Item::GetPropertyCompareString colours a higher number green and a lower one red. For costs and cooldowns lower is better, so
// those are swapped here. Whole-number stats that went down were grey (the game reads their bits as a float); they get their colour too.
void SetupCompare(Feature& feature)
{
    static const uint8_t expected[] = { 0xF3, 0x0F, 0x10, 0x4D, 0xC8, 0x0F, 0x57, 0xC0 };       // movss xmm1, [rbp-38h] (the difference); xorps xmm0, xmm0
    static const uint8_t idLoad[] = { 0x48, 0x8B, 0x9D, 0x48, 0x09, 0x00, 0x00 };              // 17A546C: the property id is at [rbp+948h]
    if (!feature.Expect(0x17A546C, idLoad, sizeof(idLoad))) return;
    static const uint8_t code[] = {
        0xF3, 0x0F, 0x10, 0x4D, 0xC8,                    // 0:  movss xmm1, [rbp-38h]
        0x0F, 0x57, 0xC0,                                // 5:  xorps xmm0, xmm0
        0x83, 0x7D, 0xCC, 0x00,                          // 8:  cmp dword [rbp-34h], 0    (set only for a negative whole number)
        0x74, 0x09,                                      // 12: je 23
        0xB8, 0x00, 0x00, 0x80, 0xBF,                    // 14: mov eax, -1.0f
        0x66, 0x0F, 0x6E, 0xC8,                          // 19: movd xmm1, eax
        0x48, 0x8B, 0x85, 0x48, 0x09, 0x00, 0x00,        // 23: mov rax, [rbp+948h]
        0x48, 0x8B, 0x00,                                // 30: mov rax, [rax]
        0x48, 0xC1, 0xE8, 0x35,                          // 33: shr rax, 53               (the property)
        0x8D, 0x90, 0x7F, 0xFE, 0xFF, 0xFF,              // 37: lea edx, [rax-181h]       (EnduranceCostChangePct, ...Keywrd, ...Tab)
        0x83, 0xFA, 0x03,                                // 43: cmp edx, 3
        0x72, 0x0B,                                      // 46: jb 59
        0x2D, 0xD1, 0x00, 0x00, 0x00,                    // 48: sub eax, 0D1h             (CooldownModifier: five in a row)
        0x83, 0xF8, 0x05,                                // 53: cmp eax, 5
        0x72, 0x01,                                      // 56: jb 59
        0xC3,                                            // 58: ret
        0x0F, 0x28, 0xD1,                                // 59: movaps xmm2, xmm1
        0x0F, 0x28, 0xC8,                                // 62: movaps xmm1, xmm0
        0x0F, 0x28, 0xC2,                                // 65: movaps xmm0, xmm2
        0xC3,                                            // 68: ret
    };
    uint8_t* thunk = AllocateNear(sizeof(code));
    if (!thunk) { feature.Fail("no memory near the game"); return; }
    std::memcpy(thunk, code, sizeof(code));
    PatchCall(feature, 0x17A57F9, thunk, expected, sizeof(expected));
}

void SwitchOff(bool lootFilter, bool cursor)
{
    MHO_OFF = (lootFilter ? F_LOOT : 0) | (cursor ? F_CUR : 0);
}

}  // namespace Tbue::MasterUI
