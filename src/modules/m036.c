/*
 * Runlink module 36: the game's start-up. Its first function initialises the
 * game's systems in turn; the others allocate the two display list heaps
 * (display list, matrices, vertices and triangles) for a number of players.
 * Those two are Diddy Kong Racing's alloc_displaylist_heap and
 * default_alloc_displaylist_heap (DKR decomp, src/thread3_main.c, CC0), and
 * the tables are DKR's gNumF3dCmdsPerPlayer etc., here with a second row.
 * Family: none: engine and set-up code (counted with the other object behaviours in docs/runlink.md).
 */
#include "module.h"
#include "gfx.h"

extern void check_reset_and_halt();
extern void func_m025_00308(void *sched);
extern void runlink_module_release(s32 arg0);
extern void audspat_init(void);
extern s32 func_80042FEC(void);
extern void tex_init_textures(void);
extern void allocate_object_model_pools(void);
extern void func_m034_00000(void);
extern void zones_reset(void);
extern void func_800436C0(void *arg0, void *arg1);
extern void func_80064D9C(void);
extern void func_m026_002F8(void);
extern void func_8005AB00(void);
extern void screen_lines_init(void);
extern void level_effects_clear(void);
extern void coronas_init(void);
extern void func_m035_00000(void);
extern void init_controller_paks(void);
extern void menu_buffers_init(void);
extern void anim_system_init(void);
extern void transition_buffers_init(void);
extern void func_80052678(void);
extern void debug_trace_init(void);
extern void video_players_reset(void);
extern void func_80096BB0(void *mq, void *msg, s32 count);                  /* osCreateMesgQueue */
extern void osScAddClient(void *sched, void *client, void *mq, u8 id);      /* osScAddClient */
extern s32 func_8000E624(s32 arg0);
extern void func_80097F70(u64 arg0, Gfx **dl); /* a 64-bit first argument (0 passed as two halves) */
extern void func_80048E20(s32 arg0);
extern void level_global_init(void);
extern void game_settings_reset(void *arg0);
extern void multiplayer_characters_reset(void);
extern void *func_8004A57C(s32 size, u32 colour);                      /* DKR mempool_alloc_safe */
extern void *func_8004A828(s32 size, void *address, u32 colour);       /* DKR mempool_alloc_fixed */
extern void func_8004AA80(void *data);                                 /* DKR mempool_free */
extern s32 mempool_free_timer_get(void);
extern void func_8004AA08(s32 state);

extern s32 D_800A32A8;
extern s32 D_800A32B0;
extern Gfx * N64P gDisplayLists[2];
extern Gfx * N64P gCurrDisplayList;
extern Mtx * N64P gMatrixHeap[2];
extern Mtx * N64P gGameCurrMatrix;
extern Vertex * N64P gVertexHeap[2];
extern Vertex * N64P gGameCurrVertexList;
extern Triangle * N64P gTriangleHeap[2];
extern Triangle * N64P gGameCurrTriList;
extern u8 D_800FB440[];         /* the scheduler */
extern s32 D_800FD748;
extern u8 D_800FD7A8[];
extern s32 D_800FD7B8;
extern s32 gSPTaskNum;
extern s32 gPrevPlayerCount;
extern void * N64P gSettingsPtr;
extern s32 gCurrNumF3dCmdsPerPlayer;
extern s32 gCurrNumHudMatPerPlayer;
extern s32 gCurrNumHudTrisPerPlayer;
extern s32 gCurrNumHudVertsPerPlayer;
extern u8 D_800FD7F0[];
extern u8 D_800FD7FC[];
extern u8 D_800FD800[];
extern s32 D_800FD818;

static s32 sNumF3dCmdsPerPlayer[2][4] = { { 4500, 7168, 10240, 12288 }, { 5120, 5632, 6144, 6656 } };
static s32 sNumVertsPerPlayer[2][4] = { { 800, 1024, 1280, 1536 }, { 1024, 1024, 1024, 1024 } };
static s32 sNumMatPerPlayer[2][4] = { { 280, 384, 512, 640 }, { 300, 300, 300, 300 } };
static s32 sNumTrisPerPlayer[2][4] = { { 20, 30, 40, 50 }, { 20, 20, 20, 20 } };
static u32 sM036Key[4] = { 0xEC3CB676, 0xB81DBB8F, 0x6B3A80EC, 0xEDEA5B02 };

static void game_globals_init(void);
static void default_alloc_displaylist_heap(void);

/* Start-up: initialises each game system in turn, unloading the helper modules, then the display lists */
void func_m036_00000(void) {
    check_reset_and_halt();
    func_m025_00308(D_800FB440);
    runlink_module_release(0x19);
    check_reset_and_halt();
    audspat_init();
    D_800A32B0 = func_80042FEC();
    tex_init_textures();
    check_reset_and_halt();
    allocate_object_model_pools();
    check_reset_and_halt();
    func_m034_00000();
    runlink_module_release(0x22);
    check_reset_and_halt();
    zones_reset();
    func_800436C0(sM036Key, D_800FD7A8);
    runlink_module_release(0x2D);
    check_reset_and_halt();
    func_80064D9C();
    check_reset_and_halt();
    func_m026_002F8();
    runlink_module_release(0x1A);
    check_reset_and_halt();
    func_8005AB00();
    check_reset_and_halt();
    game_globals_init();
    check_reset_and_halt();
    screen_lines_init();
    level_effects_clear();
    check_reset_and_halt();
    coronas_init();
    check_reset_and_halt();
    func_m035_00000();
    runlink_module_release(0x23);
    check_reset_and_halt();
    init_controller_paks();
    check_reset_and_halt();
    menu_buffers_init();
    check_reset_and_halt();
    anim_system_init();
    transition_buffers_init();
    check_reset_and_halt();
    func_80052678();
    debug_trace_init();
    video_players_reset();
    default_alloc_displaylist_heap();
    func_80096BB0(D_800FD800, D_800FD7FC, 1);
    osScAddClient(D_800FB440, D_800FD7F0, D_800FD800, 3);
    D_800FD818 = 0;
    check_reset_and_halt();
    D_800FD7B8 = func_8000E624(0x34);
    gSPTaskNum = 0;
    gCurrDisplayList = gDisplayLists[gSPTaskNum];
    gDPFullSync(gCurrDisplayList++);
    gSPEndDisplayList(gCurrDisplayList++);
    func_80097F70(0, &gCurrDisplayList);
    func_80048E20(0xD43E);
}

/* Initialises the level globals and allocates and resets the game settings (module m036, 0x00250). */
static void game_globals_init(void) {
    level_global_init();
    D_800FD748 = 0;
    gSettingsPtr = func_8004A57C(0x538, -1);
    game_settings_reset(gSettingsPtr);
    multiplayer_characters_reset();
    D_800A32A8 = 0x04000000;
}

/* DKR alloc_displaylist_heap */
void func_m036_002A8(s32 numberOfPlayers) {
    s32 num;
    s32 totalSize;
    s32 state;

    if (numberOfPlayers != gPrevPlayerCount) {
        gPrevPlayerCount = numberOfPlayers;
        num = numberOfPlayers;
        state = mempool_free_timer_get();
        func_8004AA08(0);
        totalSize = (sNumF3dCmdsPerPlayer[0][num] * sizeof(Gfx)) + (sNumMatPerPlayer[0][num] * sizeof(Mtx)) +
                    (sNumVertsPerPlayer[0][num] * sizeof(Vertex)) + (sNumTrisPerPlayer[0][num] * sizeof(Triangle));
        func_8004AA80(gDisplayLists[0]);
        func_8004AA80(gDisplayLists[1]);
        gDisplayLists[0] = (Gfx *) func_8004A828(totalSize, gDisplayLists[0], 0xFF0000FF);
        gDisplayLists[1] = (Gfx *) func_8004A828(totalSize, gDisplayLists[1], 0xFFFF00FF);
        if (gDisplayLists[0] == NULL || gDisplayLists[1] == NULL) {
            if (gDisplayLists[0] != NULL) {
                func_8004AA80(gDisplayLists[0]);
                gDisplayLists[0] = NULL;
            }
            if (gDisplayLists[1] != NULL) {
                func_8004AA80(gDisplayLists[1]);
                gDisplayLists[1] = NULL;
            }
            default_alloc_displaylist_heap();
        }
        gMatrixHeap[0] = (Mtx *) ((u8 *) gDisplayLists[0] + (sNumF3dCmdsPerPlayer[0][num] * sizeof(Gfx)));
        gTriangleHeap[0] = (Triangle *) ((u8 *) gMatrixHeap[0] + (sNumMatPerPlayer[0][num] * sizeof(Mtx)));
        gVertexHeap[0] = (Vertex *) ((u8 *) gTriangleHeap[0] + (sNumTrisPerPlayer[0][num] * sizeof(Triangle)));
        gMatrixHeap[1] = (Mtx *) ((u8 *) gDisplayLists[1] + (sNumF3dCmdsPerPlayer[0][num] * sizeof(Gfx)));
        gTriangleHeap[1] = (Triangle *) ((u8 *) gMatrixHeap[1] + (sNumMatPerPlayer[0][num] * sizeof(Mtx)));
        gVertexHeap[1] = (Vertex *) ((u8 *) gTriangleHeap[1] + (sNumTrisPerPlayer[0][num] * sizeof(Triangle)));
        gCurrNumF3dCmdsPerPlayer = sNumF3dCmdsPerPlayer[0][num];
        gCurrNumHudMatPerPlayer = sNumMatPerPlayer[0][num];
        gCurrNumHudTrisPerPlayer = sNumTrisPerPlayer[0][num];
        gCurrNumHudVertsPerPlayer = sNumVertsPerPlayer[0][num];
        func_8004AA08(state);
    }
    gCurrDisplayList = gDisplayLists[gSPTaskNum];
    gGameCurrMatrix = gMatrixHeap[gSPTaskNum];
    gGameCurrTriList = gTriangleHeap[gSPTaskNum];
    gGameCurrVertexList = gVertexHeap[gSPTaskNum];
    gDPFullSync(gCurrDisplayList++);
    gSPEndDisplayList(gCurrDisplayList++);
}

/* DKR default_alloc_displaylist_heap (module m036, 0x00564). */
static void default_alloc_displaylist_heap(void) {
    s32 numberOfPlayers;
    s32 totalSize;

    numberOfPlayers = 3;
    gPrevPlayerCount = numberOfPlayers;
    totalSize = (sNumF3dCmdsPerPlayer[0][numberOfPlayers] * sizeof(Gfx)) +
                (sNumMatPerPlayer[0][numberOfPlayers] * sizeof(Mtx)) +
                (sNumVertsPerPlayer[0][numberOfPlayers] * sizeof(Vertex)) +
                (sNumTrisPerPlayer[0][numberOfPlayers] * sizeof(Triangle));

    gDisplayLists[0] = (Gfx *) func_8004A57C(totalSize, 0xFF0000FF);
    gMatrixHeap[0] = (Mtx *) ((u8 *) gDisplayLists[0] + (sNumF3dCmdsPerPlayer[0][numberOfPlayers] * sizeof(Gfx)));
    gVertexHeap[0] = (Vertex *) ((u8 *) gMatrixHeap[0] + (sNumMatPerPlayer[0][numberOfPlayers] * sizeof(Mtx)));
    gTriangleHeap[0] =
        (Triangle *) ((u8 *) gVertexHeap[0] + (sNumVertsPerPlayer[0][numberOfPlayers] * sizeof(Vertex)));

    gDisplayLists[1] = (Gfx *) func_8004A57C(totalSize, 0xFFFF00FF);
    gMatrixHeap[1] = (Mtx *) ((u8 *) gDisplayLists[1] + (sNumF3dCmdsPerPlayer[0][numberOfPlayers] * sizeof(Gfx)));
    gVertexHeap[1] = (Vertex *) ((u8 *) gMatrixHeap[1] + (sNumMatPerPlayer[0][numberOfPlayers] * sizeof(Mtx)));
    gTriangleHeap[1] =
        (Triangle *) ((u8 *) gVertexHeap[1] + (sNumVertsPerPlayer[0][numberOfPlayers] * sizeof(Vertex)));

    gCurrNumF3dCmdsPerPlayer = sNumF3dCmdsPerPlayer[0][numberOfPlayers];
    gCurrNumHudMatPerPlayer = sNumMatPerPlayer[0][numberOfPlayers];
    gCurrNumHudTrisPerPlayer = sNumTrisPerPlayer[0][numberOfPlayers];
    gCurrNumHudVertsPerPlayer = sNumVertsPerPlayer[0][numberOfPlayers];
}
