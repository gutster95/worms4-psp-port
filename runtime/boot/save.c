/* The memory card of the game as a real PSP savegame.
   The game uses nine functions of Sony's card library (sceMc*); they are replaced here (hooks.c). There is a card in slot 1 only and it holds the game's one file; the two files with the
   icon for the PS2's own menu are accepted and forgotten. The first question about the card loads the savegame, closing the written file saves it: PSP utility in its automatic modes, no dialog
   of the PSP, the game's own menus ask and report. Everything runs until it is done, so "saved" is only shown when it is true. */
#include <pspkernel.h>
#include <pspdisplay.h>
#include <psputility.h>
#include <string.h>
#include <stdio.h>
#include "boot.h"
#include "save_icon.h"
#define CARD_MAX 0x20040                                        /* the game's file has always 128 KB (PS2.SaveSize) */
enum { INFO = 1, OPEN, CLOSE, SEEK, READ, WRITE, FLUSH = 10, MKDIR, FORMAT = 16 };
extern void *gx_memory(u32 n), gx_release(void *p), vol_give(void), vol_back(void); extern char home[];
typedef struct { u32 magic, size, sum, made; } Head;            /* made: the directory of the game exists on the card */
static struct { Head h; u8 data[]; } *card; static int asked, cmd, result, changed, was_told;
static struct { u8 used, real, wrote; u32 pos, size; } file[4];
static SceUtilitySavedataParam sp __attribute__((aligned(64)));

static u32 check(void) { u32 h = 2166136261u; for (u32 i = 0; i < card->h.size; i++) h = (h ^ card->data[i]) * 16777619u; return h; }
/* the background of the savegame in the PSP's menu: the one of the program itself (PIC1.PNG in EBOOT.PBP). Without it the savegame just has none */
static void *background(u32 *size) {
    char name[160]; u32 head[10]; void *b = 0; snprintf(name, sizeof name, "%s/EBOOT.PBP", home); SceUID f = sceIoOpen(name, PSP_O_RDONLY, 0); if (f < 0) return 0;
    if (sceIoRead(f, head, sizeof head) == sizeof head && head[0] == 0x50425000) {
        u32 n = head[7] - head[6]; if (n && n <= 400000 && (b = gx_memory((n + 63) & ~63))) { sceIoLseek32(f, head[6], PSP_SEEK_SET); if (sceIoRead(f, b, n) != (int)n) { gx_release(b); b = 0; } else *size = n; }
    }
    sceIoClose(f); return b;
}
static int dialog(int mode, void *back, u32 back_size) {
    memset(&sp, 0, sizeof sp);
    sp.base.size = (unsigned)((char *)&sp.utilityData - (char *)&sp) + sizeof sp.utilityData;       /* without the fields of later firmware: the real PSP refuses the full size (80110388) */
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &sp.base.language); sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_UNKNOWN, &sp.base.buttonSwap);
    sp.base.graphicsThread = 0x11; sp.base.accessThread = 0x13; sp.base.fontThread = 0x12; sp.base.soundThread = 0x10;
    sp.mode = mode; sp.overwrite = 1; strcpy(sp.gameName, "W4MPSP000"); strcpy(sp.saveName, "SAVE0"); strcpy(sp.fileName, "SAVE.BIN");
    sp.dataBuf = card; sp.dataBufSize = CARD_MAX; sp.dataSize = mode == PSP_UTILITY_SAVEDATA_AUTOSAVE ? sizeof(Head) + card->h.size : CARD_MAX;
    strcpy(sp.sfoParam.title, "Worms 4: Mayhem (PSP port)"); strcpy(sp.sfoParam.savedataTitle, "Saved game"); strcpy(sp.sfoParam.detail, "Progress, teams and settings."); sp.sfoParam.parentalLevel = 1;
    sp.icon0FileData.buf = (void *)save_icon; sp.icon0FileData.bufSize = sp.icon0FileData.size = sizeof save_icon; if (back) { sp.pic1FileData.buf = back; sp.pic1FileData.bufSize = sp.pic1FileData.size = back_size; } sp.focus = PSP_UTILITY_SAVEDATA_FOCUS_LATEST;
    int r = sceUtilitySavedataInitStart(&sp); if (r < 0) { sp.base.result = r; return 0; }
    for (int i = 0; i < 60 * 30; i++) {
        int s = sceUtilitySavedataGetStatus(); if (s == PSP_UTILITY_DIALOG_VISIBLE) sceUtilitySavedataUpdate(1); else if (s == PSP_UTILITY_DIALOG_QUIT) sceUtilitySavedataShutdownStart(); else if (s == PSP_UTILITY_DIALOG_NONE) return 0;
        sceDisplayWaitVblankStart();
    }
    sp.base.result = -1; return 0;
}
static int utility(SceSize n, void *arg) {
    int mode = *(int *)arg; u32 size = 0; void *back = mode == PSP_UTILITY_SAVEDATA_AUTOSAVE ? background(&size) : 0;
    dialog(mode, back, size); if (back) gx_release(back); else if (mode == PSP_UTILITY_SAVEDATA_AUTOSAVE) say("savegame: no background picture\n"); return 0;
}
/* on a thread of its own: the game's threads have their stacks in the game's memory, which the PSP's kernel does not like */
static int run(int mode) {
    u32 t = sceKernelGetSystemTimeLow(); SceUID th = sceKernelCreateThread("savedata", utility, 0x18, 0x4000, PSP_THREAD_ATTR_USER, 0); if (th < 0) return th;
    vol_give(); sceKernelStartThread(th, sizeof mode, &mode); sceKernelWaitThreadEnd(th, 0); sceKernelDeleteThread(th); vol_back();
    say("savegame: %s, result %08x, %u bytes, %u ms\n", mode == PSP_UTILITY_SAVEDATA_AUTOSAVE ? "saved" : "loaded", (unsigned)sp.base.result, (unsigned)card->h.size, (unsigned)(sceKernelGetSystemTimeLow() - t) / 1000); return sp.base.result;
}
static int store(void) { card->h.sum = check(); return run(PSP_UTILITY_SAVEDATA_AUTOSAVE) ? -5 : 0; }
#ifdef VOLTEST
void save_test(void) { if (card) store(); }                     /* writes what was loaded, in the middle of a match */
#endif
static int ready(void) {
    if (asked) return card != 0; asked = 1; card = gx_memory(CARD_MAX); if (!card) { say("savegame: no memory\n"); return 0; }
    memset(card, 0, sizeof(Head)); int r = run(PSP_UTILITY_SAVEDATA_AUTOLOAD);
    if (r || card->h.magic != 0x47533457 || card->h.size > CARD_MAX - sizeof(Head) || card->h.sum != check()) { if (!r) say("savegame: damaged, not used\n"); memset(card, 0, sizeof(Head)); card->h.magic = 0x47533457; }
#ifdef SAVETEST                                                 /* saves what was just loaded */
    store();
#endif
    return 1;
}
static int done(int c, int r) { cmd = c; result = r; return 0; }

int mc_slots(int port) { return 1; }
int mc_info(int port, int slot, int *type, int *space, int *format) {
    int there = port == 0 && ready(); if (type) *type = there ? 2 : 0; if (space) *space = there ? 4000 : 0; if (format) *format = there;
    int r = there ? was_told ? 0 : -1 : -10; if (there) was_told = 1; return done(INFO, r);
}
int mc_open(int port, int slot, const char *name, int mode) {
    if (port || !ready()) return done(OPEN, -10);
    if (mode & 0x40) { int r = card->h.made ? -4 : 0; card->h.made = 1; return done(MKDIR, r); }
    const char *s = strrchr(name, '/'); s = s ? s + 1 : name; int real = !strcmp(s, "BESLES-53096W4MA"), i = 0;
    if (!(mode & 0x200) && !(real && card->h.size)) return done(OPEN, -4);
    while (i < 4 && file[i].used) i++; if (i == 4) return done(OPEN, -7);
    memset(file + i, 0, sizeof *file); file[i].used = 1; file[i].real = real; return done(OPEN, i);
}
int mc_mkdir(int port, int slot, const char *name) { return mc_open(port, slot, name, 0x40); }
#define GOOD(f) ((u32)(f) < 4 && file[f].used)
int mc_close(int f) { if (!GOOD(f)) return done(CLOSE, -4); file[f].used = 0; int r = 0; if (file[f].real && changed) { r = store(); if (!r) changed = 0; } return done(CLOSE, r); }
int mc_seek(int f, int at, int from) { if (!GOOD(f)) return done(SEEK, -4); int size = file[f].real ? card->h.size : file[f].size, p = at + (from == 1 ? (int)file[f].pos : from == 2 ? size : 0); if (p < 0) p = 0; file[f].pos = p; return done(SEEK, p); }
int mc_read(int f, void *to, int n) {
    if (!GOOD(f)) return done(READ, -4); int left = file[f].real ? (int)card->h.size - (int)file[f].pos : 0; if (n > left) n = left; if (n < 0) n = 0;
    memcpy(to, card->data + file[f].pos, n); file[f].pos += n; return done(READ, n);
}
int mc_write(int f, const void *from, int n) {
    if (!GOOD(f) || n < 0) return done(WRITE, -4);
    if (file[f].real) {
        if (file[f].pos + n > CARD_MAX - sizeof(Head)) { say("savegame: too large: %d bytes at %u\n", n, (unsigned)file[f].pos); return done(WRITE, -3); }
        if (!file[f].wrote) { file[f].wrote = 1; if (!file[f].pos) card->h.size = 0; } memcpy(card->data + file[f].pos, from, n); changed = 1;
        if (file[f].pos + n > card->h.size) card->h.size = file[f].pos + n;
    }
    file[f].pos += n; if (file[f].pos > file[f].size) file[f].size = file[f].pos; return done(WRITE, n);
}
int mc_flush(int f) { return done(FLUSH, GOOD(f) ? 0 : -4); }
int mc_format(int port, int slot) { if (port || !ready()) return done(FORMAT, -10); card->h.size = card->h.made = 0; return done(FORMAT, 0); }
int mc_sync(int mode, int *c, int *r) { if (!cmd) return -1; if (c) *c = cmd; if (r) *r = result; cmd = 0; return 1; }
