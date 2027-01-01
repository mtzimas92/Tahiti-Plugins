/* Jarvis shim for the loot filter: the game's functions and globals are found from the image base at run time. */
extern unsigned char *MHO_BASE;
#define g_curgame (*(u8 **)(MHO_BASE + 0x2c4c660))
#define g_invalid_ref (*(u64 *)(MHO_BASE + 0x2c69c40))
#define g_gamedb (*(u8 **)(MHO_BASE + 0x2c5c0e8))
#define get_prop ((u64 *(*)(void *, u64 *, u64))(MHO_BASE + 0x170d620))
#define lookup_proto ((void *(*)(void *, u64 *))(MHO_BASE + 0x158e290))
#define as_rarity ((void *(*)(void *))(MHO_BASE + 0x13ebf70))
#define local_player ((u8 *(*)(void *, int))(MHO_BASE + 0x1754540))
#define show_items ((void (*)(u8 *, int))(MHO_BASE + 0x14f7e20))
/* the game's "current game" scope, open while it runs a frame: label text needs it */
#define scope_enter ((void (*)(u64 *, void *))(MHO_BASE + 0x18c4ea0))
#define scope_leave ((void (*)(u64 *))(MHO_BASE + 0x18c5230))
#define actor_set_hidden ((void (*)(void *, int))(MHO_BASE + 0xa05190))
#define cm_ctx_init ((void (*)(void *))(MHO_BASE + 0x1808140))
#define cm_alloc ((void *(*)(void))(MHO_BASE + 0x59f580))
#define ls_make ((void *(*)(void *, void *, void *, u32, const char *))(MHO_BASE + 0x187b1c0))
#define ls_assign ((void (*)(void *, void *))(MHO_BASE + 0x187c990))
#define ls_free ((void (*)(void *))(MHO_BASE + 0x187be80))
#define cm_send ((void (*)(void *, void *))(MHO_BASE + 0x1a99210))
#define get_uiglobals ((u8 *(*)(u8 *))(MHO_BASE + 0x169a640))
#define str_assign ((void *(*)(void *, const char *, u64))(MHO_BASE + 0x595960))
#define get_path_name ((FStr *(*)(u8 *, FStr *, u8 *))(MHO_BASE + 0x79c930))
#define app_free ((void (*)(void *))(MHO_BASE + 0x720f60))
#define gobj_data (*(u8 ***)(MHO_BASE + 0x2c23b88))
#define gobj_num (*(int *)(MHO_BASE + 0x2c23b90))
#define canvas_tile (MHO_BASE + 0x0ebb4f0)
#define canvas_print (MHO_BASE + 0x0ecb4c0)
#define canvas_color (MHO_BASE + 0x0ec8d90)
#define st loot_st
extern void *imp_PeekMessageW, *imp_CreateFileW, *imp_ReadFile, *imp_WriteFile, *imp_CloseHandle, *imp_GetModuleFileNameW;
extern void dps_render(u8 *obj, u8 *canvas);
extern int hk_peek(void *m, void *hwnd, u32 lo, u32 hi, u32 remove);
#define prev_render ((u8 *)dps_render)
#define prev_peek ((u8 *)hk_peek)
/* the originals of the game methods we wrap: MinHook trampolines, set by the installer */
u64 (*orig_spawn)(u8 *, u64, u64, u64);
u64 (*orig_init)(u8 *, u64, u64, u64);
u64 (*orig_reveal)(u8 *, u64, u64, u64);
u64 (*orig_hl)(u8 *, u64, u64, u64);
u64 (*orig_edge)(u8 *, u64, u8 *, u64);
