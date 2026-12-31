/* The PSP's own keyboard for the game's text fields (names of teams and worms, numbers).
   The game opens its own on-screen keyboard: a window that keeps the text at +208, the old text at +212 and the field it belongs to at +176. As soon as it is ready the PSP's keyboard
   comes up between two pictures, in front of the picture last shown; afterwards the game sees a press of circle (take the text) or triangle (leave it), so everything goes the game's own way.
   nokeyboard.txt: the game's own keyboard as on the PS2. */
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspge.h>
#include <pspgu.h>
#include <pspctrl.h>
#include <psputility.h>
#include <string.h>
#include "boot.h"
#define ROOM 128
#define FB_SIZE (512 * 272 * 2)
#define NFB 5               /* as in gfx.c */
extern u32 node_call(u32 a, u32 b, u32 fn); extern float node_width(u32 a, u32 b, u32 fn) __asm__("node_call");
static u32 window; static int want, have, press, wait, button;           /* window: the game's keyboard; want: open ours; have: a text is ready; press, wait: button for the game */
static u16 before[ROOM], after[ROOM], title[] = u"Worms 4: Mayhem"; static char text[ROOM * 3];
static u32 list[256] __attribute__((aligned(64))); static PspGeContext ge __attribute__((aligned(64)));
static int frame_at, outcome, chars, digits;
#define G(a) (*(volatile u32 *)(a))

/* the game's texts are UTF-8 */
static int from_utf8(const char *s, u16 *to, int room) {
    int n = 0; const u8 *p = (const u8 *)s; while (*p && n < room - 1) { u32 c = *p++; if (c >= 0xe0 && p[0] && p[1]) { c = (c & 15) << 12 | (p[0] & 63) << 6 | (p[1] & 63); p += 2; } else if (c >= 0xc0 && p[0]) { c = (c & 31) << 6 | (p[0] & 63); p++; } to[n++] = c; }
    to[n] = 0; return n;
}
static char *to_utf8(char *o, u32 c) { if (c < 0x80) *o++ = c; else if (c < 0x800) { *o++ = 0xc0 | c >> 6; *o++ = 0x80 | (c & 63); } else { *o++ = 0xe0 | c >> 12; *o++ = 0x80 | (c >> 6 & 63); *o++ = 0x80 | (c & 63); } *o = 0; return o; }
/* Is it on the game's own keyboard? Only those characters are in its fonts. */
static int key(const char *s, u32 c) { u16 w[3]; return s && from_utf8(s, w, 3) == 1 && w[0] == c; }
static int known(u32 c) {
    if (c == ' ') return !digits;
    for (u32 p = G(window + 180); p < G(window + 184); p += 4) {
        u32 e = G(p); if (key((char *)G(e + 4), c) || key((char *)G(e + 8), c)) return 1;
        for (u32 q = G(e + 12); q < G(e + 16); q += 4) { u32 g = G(q); if (key((char *)G(g + 4), c) || key((char *)G(g + 8), c)) return 1; }
    }
    return 0;
}

static void released(int most) { SceCtrlData d; while (most-- > 0) { sceCtrlPeekBufferPositive(&d, 1); if (!(d.Buttons & 0xffff)) return; sceDisplayWaitVblankStart(); } }
/* on a thread of its own, see save.c */
static int keyboard(SceSize n, void *arg) {
    static SceUtilityOskParams p; static SceUtilityOskData d; memset(&p, 0, sizeof p); memset(&d, 0, sizeof d); outcome = PSP_UTILITY_OSK_RESULT_CANCELLED;
    released(30); sceGeSaveContext(&ge);
    d.language = PSP_UTILITY_OSK_LANGUAGE_DEFAULT; d.lines = 1; d.inputtype = digits ? PSP_UTILITY_OSK_INPUTTYPE_LATIN_DIGIT : PSP_UTILITY_OSK_INPUTTYPE_LATIN_DIGIT | PSP_UTILITY_OSK_INPUTTYPE_LATIN_SYMBOL | PSP_UTILITY_OSK_INPUTTYPE_LATIN_LOWERCASE | PSP_UTILITY_OSK_INPUTTYPE_LATIN_UPPERCASE;
    d.desc = title; d.intext = before; d.outtext = after; d.outtextlength = ROOM; d.outtextlimit = chars;
    p.base.size = sizeof p; sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &p.base.language); sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_UNKNOWN, &p.base.buttonSwap);
    p.base.graphicsThread = 0x11; p.base.accessThread = 0x13; p.base.fontThread = 0x12; p.base.soundThread = 0x10; p.datacount = 1; p.data = &d;
    int r = sceUtilityOskInitStart(&p), at = 0, idle = 0;
    if (r < 0) say("keyboard: not possible, %08x\n", (unsigned)r);
    else for (;;) {
        /* the last picture of the game behind it; the buffer shown stays untouched, the two others take turns */
        u32 back = (frame_at + NFB - 1) % NFB * FB_SIZE, to = (frame_at + at) % NFB * FB_SIZE; at ^= 1;
        sceGuStart(GU_DIRECT, list); sceGuDrawBuffer(GU_PSM_5650, (void *)to, 512); sceGuCopyImage(GU_PSM_5650, 0, 0, 480, 272, 512, (void *)(0x04000000 + back), 0, 0, 512, (void *)(0x04000000 + to)); sceGuTexSync();
        sceGuOffset(2048 - 240, 2048 - 136); sceGuViewport(2048, 2048, 480, 272); sceGuScissor(0, 0, 480, 272); sceGuEnable(GU_SCISSOR_TEST); sceGuDisable(GU_DEPTH_TEST); sceGuFinish(); sceGuSync(GU_SYNC_FINISH, GU_SYNC_WAIT);
        int s = sceUtilityOskGetStatus();       /* the values of the other dialogs, not those in psputility_osk.h */
        if (s == PSP_UTILITY_DIALOG_VISIBLE) { sceUtilityOskUpdate(1); idle = 0; } else if (s == PSP_UTILITY_DIALOG_QUIT) sceUtilityOskShutdownStart(); else if (s == PSP_UTILITY_DIALOG_NONE) break; else if (++idle > 60 * 20) { say("keyboard: hangs in %d\n", s); break; }
        sceDisplayWaitVblankStart(); sceDisplaySetFrameBuf((void *)(0x04000000 + to), 512, PSP_DISPLAY_PIXEL_FORMAT_565, PSP_DISPLAY_SETBUF_IMMEDIATE);
    }
    if (r >= 0) outcome = d.result;
    sceGeDrawSync(0); sceGeRestoreContext(&ge); released(120); return 0;
}
/* gfx.c, between two pictures: the GE is idle, picture n - 1 is on screen */
int osk_wanted(void) { return want; }
int osk_between(u32 n) {
    if (!want) return 0; want = 0; frame_at = n % NFB; have = 0; memset(after, 0, sizeof after);
    const char *old = (const char *)G(window + 208); if (!old || !*old) old = (const char *)G(window + 212);
    from_utf8(old ? old : "", before, ROOM); u32 field = G(window + 176); digits = G(window + 220) & 255; chars = field ? G(field + 36) : 0; if (digits) chars = 9; if (chars < 1 || chars > ROOM - 1) chars = 32;
    u32 t = sceKernelGetSystemTimeLow(); SceUID th = sceKernelCreateThread("keyboard", keyboard, 0x18, 0x4000, PSP_THREAD_ATTR_USER, 0); if (th < 0) return 0;
    sceKernelStartThread(th, 0, 0); sceKernelWaitThreadEnd(th, 0); sceKernelDeleteThread(th);
    char *o = text; *o = 0; int k = 0, lost = 0;
    if (outcome != PSP_UTILITY_OSK_RESULT_CANCELLED) { const u16 *s = outcome == PSP_UTILITY_OSK_RESULT_CHANGED ? after : before; for (; *s && k < chars; s++) { if (!known(*s) || (*s == '*' && o > text && o[-1] == '/')) { lost++; continue; } o = to_utf8(o, *s); k++; } have = 1; }
    press = 4; wait = 12; button = have ? 0x2000 : 0x1000; say("keyboard: %s, %d characters, %d not in the game's font, at most %d, %u ms\n", have ? "taken" : "left", k, lost, chars, (unsigned)(sceKernelGetSystemTimeLow() - t) / 1000); return 1;
}
/* pad.c, once a picture: buttons the game sees instead of the real ones, -1 none */
int osk_buttons(void) { if (want) return 0; if (wait) { wait--; return 0; } if (!press) return -1; press--; return button; }

/* in place of two calls in the game's keyboard */
static u32 opened(u32 w) { window = w; want = 1; have = press = wait = 0; return node_call(w, 0, 0x0353808 + D); }
static u32 accepted(u32 w) {
    if (have && w == window) {
        have = 0; u32 field = G(w + 176); s32 room = field ? (s32)G(field + 32) : 0;
        if (digits && field && G(field + 36)) { u32 v = 0; for (char *c = text; *c; c++) v = v * 10 + *c - '0'; if (v > G(field + 36)) { v = G(field + 36); char b[12]; int n = 0; do b[n++] = '0' + v % 10; while (v /= 10); char *o = text; while (n) *o++ = b[--n]; *o = 0; } }
        node_call(w + 208, (u32)text, 0x04ebd28 + D);
        if (room > 0) { static const char font[] = "FE.Font"; const char *f = font; u32 h = node_call((u32)&f, 0, 0x03b1920 + D); float scale = *(float *)(field + 20);      /* as wide as the game itself would allow */
            while (*text && node_width(h, G(w + 208), 0x03fd168 + D) * scale > (float)room) { char *c = text + strlen(text) - 1; while (c > text && (*c & 0xc0) == 0x80) c--; *c = 0; node_call(w + 208, (u32)text, 0x04ebd28 + D); } }
    }
    return node_call(w, 0, 0x0353c00 + D);
}
int osk_hook(void) {
    SceUID o = sceIoOpen("nokeyboard.txt", PSP_O_RDONLY, 0); if (o >= 0) { sceIoClose(o); return 1; }
#define JAL(to) (3u << 26 | ((to) >> 2 & 0x3ffffff))
    u32 *a = (u32 *)(0x03518d0 + D), *b = (u32 *)(0x0351358 + D); if (*a != JAL(0x0353808 + D) || *b != JAL(0x0353c00 + D)) return 0;
    *a = JAL((u32)opened); *b = JAL((u32)accepted); return 1;
}
