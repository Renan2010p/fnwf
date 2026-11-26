/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — scripted test runs for the PS2 build (emulator only).
 *
 * Built with FNWF_TEST="boot=night:1;60:shot;90:down:Y;92:up:Y;150:shot;200:quit"
 * the ELF boots into a state, presses pad buttons on given frames and reads
 * the drawn framebuffer back from VRAM into host:shot_<frame>.raw (640xH
 * RGBA, written through PCSX2's host: device). Without FNWF_TEST every hook
 * is an empty inline.
 */
#ifndef PS2_TEST_H
#define PS2_TEST_H

#ifndef FNWF_TEST

static inline const char *test_boot(void) { return NULL; }
static inline void test_before_frame(void) {}
static inline void test_after_draw(void) {}
static inline bool test_done(void) { return false; }
static inline bool test_480p(void) { return false; }

#else

#include <kernel.h>
#include <stdlib.h>

static int t_frame;
static bool t_quit;
static char t_boot[32];

static bool test_480p(void) { return strstr(FNWF_TEST, ";480p") != NULL; }

static const char *test_boot(void)
{
    const char *s = FNWF_TEST;
    if (strncmp(s, "boot=", 5) != 0) return NULL;
    s += 5;
    for (int i = 0; i < (int)sizeof t_boot - 1 && *s && *s != ';'; i++) t_boot[i] = *s++;
    return t_boot;
}

static int t_button(const char *n)
{
    static const char *const names[] = { "A", "B", "X", "Y", "LB", "RB", "LT", "RT", "BACK", "START",
                                         "LS", "RS", "UP", "DOWN", "LEFT", "RIGHT" };
    for (int i = 0; i < (int)(sizeof names / sizeof names[0]); i++) {
        size_t l = strlen(names[i]);
        if (!strncmp(n, names[i], l) && (n[l] == ';' || n[l] == 0)) return i;
    }
    return -1;
}

/* Calls fn(action, arg) for every "frame:action[:arg]" entry of this frame. */
static void t_scan(int frame, bool after_draw)
{
    const char *s = FNWF_TEST;
    while (*s) {
        const char *e = strchr(s, ';');
        if (*s >= '0' && *s <= '9') {
            int f = atoi(s);
            const char *a = strchr(s, ':');
            if (f == frame && a && (!e || a < e)) {
                a++;
                if (!after_draw && (!strncmp(a, "down:", 5) || !strncmp(a, "up:", 3))) {
                    vg_event ev;
                    bool down = a[0] == 'd';
                    int b = t_button(a + (down ? 5 : 3));
                    memset(&ev, 0, sizeof ev);
                    ev.type = down ? VG_EV_PAD_DOWN : VG_EV_PAD_UP;
                    ev.button = b;
                    if (b >= 0) vg_app_event(&ev);
                } else if (!after_draw && !strncmp(a, "quit", 4)) {
                    t_quit = true;
                } else if (after_draw && !strncmp(a, "shot", 4)) {
#if !FNWF_PS2_SOFT
                    extern void test_shot(int frame, int target);
                    test_shot(frame, a[4] == ':' ? atoi(a + 5) : 0);
#endif
                }
            }
        }
        if (!e) break;
        s = e + 1;
    }
}

static void test_before_frame(void)
{
    t_frame++;
    t_scan(t_frame, false);
}
static void test_after_draw(void) { t_scan(t_frame, true); }
static bool test_done(void)
{
    if (t_quit) printf("fnwf: test finished at frame %d\n", t_frame);
    return t_quit;
}

#if !FNWF_PS2_SOFT
/* GS → EE: a local→host transfer read through the VIF1 FIFO. */
#define D1_CHCR ((volatile u32 *)0x10009000)
#define D1_MADR ((volatile u32 *)0x10009010)
#define D1_QWC ((volatile u32 *)0x10009020)
#define VIF1_STAT ((volatile u32 *)0x10003c00)

void test_shot(int frame, int target)
{
    static u64 pkt[16] __attribute__((aligned(64)));
    u32 vram;
    int fbw, w, h, qwc;
    u32 *buf;
    u64 *p = pkt;
    char path[64];
    FILE *f;
    if (!ps2_gs_target_info(target, &vram, &fbw, &w, &h)) return;
    if (target == 0) vram = ps2_gs_screen_vram();
    w = (w + 3) & ~3;
    qwc = w * h * 4 / 16;
    buf = memalign(64, (size_t)w * (size_t)h * 4u);
    if (!buf) return;

    *p++ = GIF_TAG(5, 1, 0, 0, GSKIT_GIF_FLG_PACKED, 1);
    *p++ = GIF_AD;
    *p++ = (u64)(vram / 256u) | ((u64)fbw << 16) | ((u64)GS_PSM_CT32 << 24);
    *p++ = 0x50; /* BITBLTBUF: source = this frame's buffer */
    *p++ = 0;
    *p++ = 0x51; /* TRXPOS */
    *p++ = (u64)w | ((u64)h << 32);
    *p++ = 0x52; /* TRXREG */
    *p++ = 0;
    *p++ = 0x61; /* FINISH */
    *p++ = 1;
    *p++ = 0x53; /* TRXDIR: local → host */
    FlushCache(0);
    dmaKit_wait_fast();
    GS_SETREG_CSR_FINISH(1);
    dmaKit_send(DMA_CHANNEL_GIF, pkt, 6);
    dmaKit_wait_fast();
    while (!(*GS_CSR & 2)) {
    }

    *VIF1_STAT = 1u << 23; /* FIFO direction: GS → EE */
    *GS_BUSDIR = 1;
    *D1_QWC = (u32)qwc;
    *D1_MADR = (u32)buf & 0x0FFFFFFFu;
    *D1_CHCR = 0x100; /* to memory, normal mode, start */
    __asm__ volatile("sync.l");
    while (*D1_CHCR & 0x100) {
    }
    *GS_BUSDIR = 0;
    *VIF1_STAT = 0;
    FlushCache(0);

    snprintf(path, sizeof path, target ? "host:shot_%04d_t%d_%dx%d.raw" : "host:shot_%04d.raw", frame, target, w, h);
    f = fopen(path, "wb");
    if (f) {
        fwrite(buf, 4, (size_t)w * (size_t)h, f);
        fclose(f);
        printf("fnwf: wrote %s (%dx%d)\n", path, w, h);
    } else {
        printf("fnwf: cannot write %s\n", path);
    }
    free(buf);
}
#endif

#endif /* FNWF_TEST */

#endif
