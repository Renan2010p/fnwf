/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — Vigia hardware rasteriser for the PS2 GS (see ps2_gs.c).
 */
#ifndef PS2_GS_H
#define PS2_GS_H

#include <gsKit.h>

#include "vg_gpu.h"

/* After gsKit_init_screen(): uploads the static textures and returns the
 * backend to pass to vg_gpu_install(). The canvas must be the framebuffer
 * size (gs->Width x gs->Height). */
const vg_gpu *ps2_gs_init(GSGLOBAL *gs);
/* Around vg_app_frame(): begin binds this frame's back buffer; end sends the
 * queue and waits until the GS has drawn it (then call gsKit_sync_flip). */
void ps2_gs_begin_frame(void);
void ps2_gs_end_frame(void);
/* VRAM address of the buffer drawn this frame. */
u32 ps2_gs_screen_vram(void);
/* Target i (0 = the screen): VRAM address, buffer width /64, size. */
bool ps2_gs_target_info(int i, u32 *vram, int *fbw, int *w, int *h);

#endif
