/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — the security monitor.
 *
 * Every room is painted procedurally in one-point perspective, the cast is
 * placed in it, and the whole feed is graded like an old night-vision
 * camera (desaturated, green-tinted, grainy, scanlined). The map on the
 * right is a floor plan with one button per camera, including the vent.
 */
#include "fnwf_night.h"
#include "fnwf_ui.h"

#define MAP_X 1004
#define MAP_Y 368
#define MAP_W 256
#define MAP_H 300

typedef struct map_btn {
    fnwf_cam cam;
    int x, y; /* centre, map-local */
} map_btn;

static const map_btn g_map[CAM_COUNT] = {
    {CAM_STAGE, 128, 34},       {CAM_DINING, 128, 92},     {CAM_BACKSTAGE, 40, 66},
    {CAM_COVE, 40, 122},        {CAM_WEST_HALL, 90, 160},  {CAM_WEST_CORNER, 90, 222},
    {CAM_SUPPLY, 32, 190},      {CAM_EAST_HALL, 168, 160}, {CAM_EAST_CORNER, 168, 222},
    {CAM_VENT, 128, 186},
};

static vg_vec2 V2(float x, float y)
{
    vg_vec2 v;
    v.x = x;
    v.y = y;
    return v;
}

/* ── Room template: one-point perspective box ───────────────────────── */

typedef struct room {
    int x, y, w, h;      /* viewport */
    int bx, by, bw, bh;  /* back wall */
} room;

static room room_box(int x, int y, int w, int h, float bx, float by, float bw, float bh, vg_color wall, vg_color floor_col,
                     vg_color ceil_col)
{
    room r;
    r.x = x;
    r.y = y;
    r.w = w;
    r.h = h;
    r.bx = x + (int)(bx * (float)w);
    r.by = y + (int)(by * (float)h);
    r.bw = (int)(bw * (float)w);
    r.bh = (int)(bh * (float)h);
    vg_quad_fill(V2((float)x, (float)y), V2((float)(x + w), (float)y), V2((float)(r.bx + r.bw), (float)r.by),
                 V2((float)r.bx, (float)r.by), ceil_col);
    vg_quad_fill(V2((float)r.bx, (float)(r.by + r.bh)), V2((float)(r.bx + r.bw), (float)(r.by + r.bh)),
                 V2((float)(x + w), (float)(y + h)), V2((float)x, (float)(y + h)), floor_col);
    vg_quad_fill(V2((float)x, (float)y), V2((float)r.bx, (float)r.by), V2((float)r.bx, (float)(r.by + r.bh)),
                 V2((float)x, (float)(y + h)), vg_shade(wall, 0.75f));
    vg_quad_fill(V2((float)(r.bx + r.bw), (float)r.by), V2((float)(x + w), (float)y), V2((float)(x + w), (float)(y + h)),
                 V2((float)(r.bx + r.bw), (float)(r.by + r.bh)), vg_shade(wall, 0.7f));
    vg_rect_fill(r.bx, r.by, r.bw, r.bh, wall);
    return r;
}

/* Checker floor in the box's perspective. */
static void room_checker(const room *r, int rows, int cols, vg_color a, vg_color b)
{
    float fy0 = (float)(r->by + r->bh), fy1 = (float)(r->y + r->h);
    for (int i = 0; i < rows; i++) {
        float t0 = (float)i / (float)rows, t1 = (float)(i + 1) / (float)rows;
        float e0 = t0 * t0, e1 = t1 * t1;
        float y0 = fy0 + (fy1 - fy0) * e0, y1 = fy0 + (fy1 - fy0) * e1;
        float l0 = (float)r->bx + ((float)r->x - (float)r->bx) * e0, r0 = (float)(r->bx + r->bw) + ((float)(r->x + r->w) - (float)(r->bx + r->bw)) * e0;
        float l1 = (float)r->bx + ((float)r->x - (float)r->bx) * e1, r1 = (float)(r->bx + r->bw) + ((float)(r->x + r->w) - (float)(r->bx + r->bw)) * e1;
        for (int c = 0; c < cols; c++) {
            float u0 = (float)c / (float)cols, u1 = (float)(c + 1) / (float)cols;
            vg_quad_fill(V2(l0 + (r0 - l0) * u0, y0), V2(l0 + (r0 - l0) * u1, y0), V2(l1 + (r1 - l1) * u1, y1),
                         V2(l1 + (r1 - l1) * u0, y1), ((i + c) & 1) ? a : b);
        }
    }
}

/* Point on the floor: u across (-1..1), d depth (0 back wall .. 1 camera). */
static void floor_point(const room *r, float u, float d, int *px, int *py)
{
    float e = d * d;
    float y = (float)(r->by + r->bh) + (float)(r->y + r->h - (r->by + r->bh)) * e;
    float l = (float)r->bx + ((float)r->x - (float)r->bx) * e;
    float rr = (float)(r->bx + r->bw) + ((float)(r->x + r->w) - (float)(r->bx + r->bw)) * e;
    *px = (int)(l + (rr - l) * (u * 0.5f + 0.5f));
    *py = (int)y;
}

/* Character height for a depth on that floor (so they scale with distance). */
static int height_at(const room *r, float d, float base)
{
    float e = d * d;
    return (int)(base * ((float)r->bh * 1.15f + (float)(r->h - r->bh) * 1.1f * e));
}

static void place(const room *r, fnwf_char who, fnwf_pose pose, float u, float d, float scale, const fnwf_look *look)
{
    int px, py;
    floor_point(r, u, d, &px, &py);
    fnwf_draw_char(who, pose, px, py, height_at(r, d, scale), look);
}


/* ── Actors: where each animatronic stands, and how it walks in and out ── */

#define WALK_OUT 1.6f       /* seconds walking out of the room it left */
#define WALK_IN_DELAY 0.5f  /* before it shows up in the next room */
#define WALK_IN 2.0f        /* seconds walking to its spot */

typedef struct spot {
    float u, d, scale;
} spot;

static spot mk(float u, float d, float scale)
{
    spot s;
    s.u = u;
    s.d = d;
    s.scale = scale;
    return s;
}

/* Resting place of each character in each room. */
static spot rest_spot(fnwf_cam cam, int who)
{
    static const float t[CAM_COUNT][3][3] = {
        /* Cedro              Eser                 Alice */
        {{0.0f, 0.24f, 1.05f}, {0.55f, 0.18f, 1.0f}, {-0.55f, 0.18f, 0.95f}}, /* stage */
        {{-0.3f, 0.55f, 1.0f}, {0.35f, 0.45f, 0.95f}, {0.05f, 0.25f, 0.9f}},  /* dining */
        {{0.45f, 0.62f, 1.05f}, {-0.2f, 0.5f, 1.0f}, {0.0f, 0.4f, 0.95f}},    /* backstage */
        {{0.0f, 0.5f, 1.0f}, {0.0f, 0.5f, 1.0f}, {0.0f, 0.5f, 1.0f}},         /* cove (Sonk only) */
        {{-0.2f, 0.6f, 1.0f}, {0.2f, 0.55f, 1.0f}, {0.4f, 0.35f, 0.95f}},     /* west hall */
        {{0.1f, 0.78f, 1.0f}, {-0.2f, 0.75f, 1.0f}, {0.0f, 0.7f, 0.95f}},     /* west corner */
        {{0.2f, 0.5f, 1.05f}, {-0.2f, 0.55f, 1.0f}, {0.0f, 0.5f, 0.95f}},     /* supply */
        {{-0.2f, 0.6f, 1.0f}, {0.2f, 0.55f, 1.0f}, {-0.4f, 0.35f, 0.95f}},    /* east hall */
        {{-0.2f, 0.78f, 1.0f}, {0.1f, 0.75f, 1.0f}, {0.0f, 0.7f, 0.95f}},     /* east corner */
        {{0.0f, 0.5f, 1.0f}, {0.0f, 0.5f, 1.0f}, {0.0f, 0.5f, 1.0f}},         /* vent */
    };
    return mk(t[cam][who][0], t[cam][who][1], t[cam][who][2]);
}

static bool is_west(fnwf_loc l) { return l == LOC_WEST_HALL || l == LOC_WEST_CORNER || l == LOC_LEFT_DOOR || l == LOC_SUPPLY; }
static bool is_east(fnwf_loc l) { return l == LOC_EAST_HALL || l == LOC_EAST_CORNER || l == LOC_RIGHT_DOOR; }

/* Where in `cam`'s picture someone enters from / leaves toward `other`. */
static spot door_spot(fnwf_cam cam, fnwf_loc other)
{
    switch (cam) {
    case CAM_STAGE: return mk(1.45f, 0.35f, 1.0f); /* off stage right, to the dining area */
    case CAM_DINING:
        if (other == LOC_STAGE) return mk(0.0f, 0.0f, 1.0f);
        if (other == LOC_BACKSTAGE) return mk(-1.0f, 0.12f, 1.0f);
        if (other == LOC_SUPPLY) return mk(-1.45f, 0.75f, 1.0f);
        if (is_west(other)) return mk(-1.45f, 0.55f, 1.0f);
        if (is_east(other)) return mk(1.45f, 0.55f, 1.0f);
        return mk(0.0f, 0.0f, 1.0f);
    case CAM_BACKSTAGE: return mk(-0.85f, 0.05f, 1.0f);
    case CAM_WEST_HALL:
    case CAM_EAST_HALL: {
        bool west = cam == CAM_WEST_HALL;
        if (other == LOC_WEST_CORNER || other == LOC_EAST_CORNER) return mk(0.0f, 1.4f, 1.0f); /* past the camera */
        if (other == LOC_SUPPLY) return mk(-1.45f, 0.45f, 1.0f);
        if (other == LOC_VENT) return mk(west ? 0.9f : -0.9f, 0.15f, 1.0f);
        return mk(0.0f, 0.0f, 1.0f); /* far end, toward the dining area */
    }
    case CAM_WEST_CORNER:
    case CAM_EAST_CORNER:
        if (other == LOC_LEFT_DOOR || other == LOC_RIGHT_DOOR) return mk(0.0f, 0.02f, 1.0f); /* the office door */
        return mk(cam == CAM_WEST_CORNER ? -1.45f : 1.45f, 0.6f, 1.0f);
    case CAM_SUPPLY: return mk(-1.45f, 0.7f, 1.0f);
    default: return mk(0.0f, 0.0f, 1.0f);
    }
}

typedef struct actor {
    int who;
    fnwf_pose pose;
    spot at;
} actor;

static spot lerp_spot(spot a, spot b, float t)
{
    return mk(a.u + (b.u - a.u) * t, a.d + (b.d - a.d) * t, a.scale + (b.scale - a.scale) * t);
}

/* Who is visible in `cam` right now, including anyone walking in or out. */
static int gather_actors(const fnwf_night *n, fnwf_cam cam, actor *out)
{
    int k = 0;
    for (int i = 0; i < 3; i++) {
        const fnwf_bot *b = &n->ai.bots[i];
        if (!b->active) {
            if (cam == CAM_STAGE) {
                out[k].who = i;
                out[k].pose = POSE_SLUMP;
                out[k].at = rest_spot(cam, i);
                k++;
            }
            continue;
        }
        if (b->attacking) continue;
        if ((int)b->pos == (int)cam) {
            if ((int)b->prev != (int)cam && b->transit < WALK_IN_DELAY + WALK_IN) {
                float p;
                if (b->transit < WALK_IN_DELAY) continue; /* still on the way */
                p = vg_ease_in_out((b->transit - WALK_IN_DELAY) / WALK_IN);
                out[k].pose = POSE_WALK;
                out[k].at = lerp_spot(door_spot(cam, b->prev), rest_spot(cam, i), p);
            } else {
                out[k].pose = POSE_STAND;
                out[k].at = rest_spot(cam, i);
            }
            out[k].who = i;
            k++;
        } else if ((int)b->prev == (int)cam && b->transit < WALK_OUT) {
            float p = vg_ease_in_out(b->transit / WALK_OUT);
            out[k].who = i;
            out[k].pose = POSE_WALK;
            out[k].at = lerp_spot(rest_spot(cam, i), door_spot(cam, b->pos), p);
            k++;
        }
    }
    /* far to near */
    for (int i = 1; i < k; i++) {
        actor v = out[i];
        int j = i - 1;
        while (j >= 0 && out[j].at.d > v.at.d) {
            out[j + 1] = out[j];
            j--;
        }
        out[j + 1] = v;
    }
    return k;
}

static void draw_actors(const room *r, const fnwf_night *n, fnwf_cam cam, const fnwf_look *look)
{
    actor list[6];
    int k = gather_actors(n, cam, list);
    for (int i = 0; i < k; i++) {
        fnwf_look l = *look;
        if (list[i].pose == POSE_WALK) l.t = n->fx_t + (float)list[i].who * 0.7f;
        place(r, (fnwf_char)list[i].who, list[i].pose, list[i].at.u, list[i].at.d, list[i].at.scale, &l);
    }
}

static void ceiling_lamp(int x, int y, int w, float bright, float t)
{
    vg_rect_fill(x - w / 2, y, w, 6, VG_RGB(60, 60, 64));
    if (bright > 0.02f) {
        vg_rect_fill(x - w / 2 + 2, y + 6, w - 4, 3, vg_fade(VG_RGB(255, 246, 220), (int)(255 * bright)));
        vg_glow(x, y + 10, w * 2, w, VG_RGBA(255, 236, 200, (int)(90 * bright)), true);
    }
    VG_UNUSED(t);
}

static float flicker(float t, float seed)
{
    uint32_t k = vg_hash32((uint32_t)(t * 12.0f) + (uint32_t)(seed * 1000.0f));
    return (k % 17u == 0u) ? 0.15f : 1.0f;
}

/* ── Rooms ──────────────────────────────────────────────────────────── */

static void look_init(fnwf_look *l, const fnwf_night *n, float light)
{
    vg_memset(l, 0, sizeof *l);
    l->t = n->fx_t;
    l->light = light;
}

static void draw_stage(const fnwf_night *n, int x, int y, int w, int h)
{
    room r = room_box(x, y, w, h, 0.18f, 0.12f, 0.64f, 0.5f, VG_RGB(56, 30, 40), VG_RGB(60, 40, 30), VG_RGB(20, 14, 18));
    fnwf_look look;
    /* sign with bulbs */
    int sx = r.bx + r.bw / 2 - 170, sy = r.by + 18;
    vg_rect_fill(sx, sy, 340, 64, VG_RGB(30, 14, 18));
    vg_text("MÁFIA PIZZARIA", sx + 170, sy + 32, 34, VG_RGB(255, 214, 90), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    for (int i = 0; i < 18; i++) {
        bool on = ((i + (int)(n->fx_t * 3.0f)) % 3) != 0;
        vg_circle_fill(sx + 10 + i * 19, sy - 6, 4, on ? VG_RGB(255, 230, 150) : VG_RGB(80, 70, 50));
        vg_circle_fill(sx + 10 + i * 19, sy + 70, 4, on ? VG_RGB(255, 230, 150) : VG_RGB(80, 70, 50));
    }
    /* stars */
    for (int i = 0; i < 7; i++)
        vg_text("★", r.bx + 30 + i * (r.bw - 60) / 6, r.by + 120 + (i & 1) * 20, 26, VG_RGBA(255, 220, 120, 150), VG_ALIGN_CENTER);
    /* stage platform */
    vg_rect_fill(r.x, r.by + r.bh - 10, r.w, 30, VG_RGB(90, 60, 40));
    vg_rect_fill(r.x, r.by + r.bh + 20, r.w, 8, VG_RGB(50, 32, 24));
    /* curtains */
    for (int side = 0; side < 2; side++) {
        for (int f = 0; f < 6; f++) {
            int cx = side ? r.x + r.w - 40 - f * 30 : r.x + 40 + f * 30;
            vg_rect_fill(cx - 16, r.y, 32, r.by + r.bh - r.y, (f & 1) ? VG_RGB(120, 16, 24) : VG_RGB(150, 26, 34));
        }
    }
    vg_rect_fill(r.x, r.y, r.w, 46, VG_RGB(130, 20, 28));
    for (int i = 0; i < 16; i++) vg_circle_fill(r.x + i * r.w / 15, r.y + 46, r.w / 30, VG_RGB(130, 20, 28));
    /* spotlights */
    vg_glow(r.bx + r.bw / 2, r.by + r.bh - 40, 380, 220, VG_RGBA(255, 220, 170, 50), true);
    look_init(&look, n, 0.85f);
    draw_actors(&r, n, CAM_STAGE, &look);
}

static void draw_dining(const fnwf_night *n, int x, int y, int w, int h)
{
    room r = room_box(x, y, w, h, 0.3f, 0.2f, 0.4f, 0.36f, VG_RGB(52, 48, 60), VG_RGB(40, 36, 36), VG_RGB(18, 16, 22));
    fnwf_look look;
    room_checker(&r, 8, 8, VG_RGB(18, 16, 18), VG_RGB(64, 60, 60));
    /* streamers */
    for (int i = 0; i < 8; i++) {
        float t0 = (float)i / 8.0f;
        int x0 = r.x + (int)(t0 * (float)r.w), x1 = r.bx + (int)(t0 * (float)r.bw);
        vg_line_thick((float)x0, (float)r.y + 10, (float)x1, (float)r.by + 6, 3, (i & 1) ? VG_RGB(170, 60, 90) : VG_RGB(60, 120, 170));
    }
    ceiling_lamp(r.bx + r.bw / 2, r.by - 30, 60, 0.6f * flicker(n->fx_t, 1.0f), n->fx_t);
    /* tables in rows */
    for (int row = 0; row < 3; row++) {
        float d = 0.2f + (float)row * 0.28f;
        for (int side = -1; side <= 1; side += 2) {
            int ax, ay, bx2, by2;
            floor_point(&r, (float)side * 0.62f - 0.18f, d, &ax, &ay);
            floor_point(&r, (float)side * 0.62f + 0.18f, d, &bx2, &by2);
            {
                int th = (int)(18.0f + 60.0f * d * d);
                int tw = bx2 - ax;
                vg_rect_fill(ax, ay - th * 3, tw, th, VG_RGB(200, 196, 190));
                for (int k = 0; k < 6; k++)
                    vg_rect_fill(ax + k * tw / 6, ay - th * 3, tw / 12, th, VG_RGB(170, 40, 50));
                vg_rect_fill(ax + 4, ay - th * 2, 4 + tw / 40, th * 2, VG_RGB(40, 36, 36));
                vg_rect_fill(bx2 - 8 - tw / 40, ay - th * 2, 4 + tw / 40, th * 2, VG_RGB(40, 36, 36));
                /* party hats */
                for (int k = 0; k < 3; k++) {
                    int hx = ax + tw / 4 + k * tw / 4;
                    vg_tri_fill(V2((float)hx, (float)(ay - th * 3 - th)), V2((float)(hx - th / 3), (float)(ay - th * 3)),
                                V2((float)(hx + th / 3), (float)(ay - th * 3)), (k & 1) ? VG_RGB(80, 160, 220) : VG_RGB(230, 200, 60));
                }
            }
        }
    }
    look_init(&look, n, 0.6f);
    draw_actors(&r, n, CAM_DINING, &look);
}

static void spare_head(int cx, int cy, int r, vg_color c, float t)
{
    vg_ellipse_fill(cx, cy, r, r * 9 / 10, c);
    vg_ellipse_fill(cx - r / 3, cy - r / 8, r / 5, r / 4, VG_RGB(6, 6, 8));
    vg_ellipse_fill(cx + r / 3, cy - r / 8, r / 5, r / 4, VG_RGB(6, 6, 8));
    vg_rect_fill(cx - r / 3, cy + r / 3, r * 2 / 3, r / 8, VG_RGB(20, 20, 24));
    VG_UNUSED(t);
}

static void draw_backstage(const fnwf_night *n, int x, int y, int w, int h)
{
    room r = room_box(x, y, w, h, 0.25f, 0.15f, 0.5f, 0.48f, VG_RGB(40, 38, 46), VG_RGB(34, 30, 30), VG_RGB(14, 12, 16));
    fnwf_look look;
    float bulb = flicker(n->fx_t, 2.0f);
    /* shelves with spare heads */
    for (int s = 0; s < 3; s++) {
        int sy = r.by + 60 + s * 90;
        vg_rect_fill(r.bx + 10, sy, r.bw - 20, 8, VG_RGB(70, 54, 40));
        for (int k = 0; k < 4; k++) {
            vg_color hc = (k + s) % 3 == 0 ? VG_RGB(110, 80, 52) : ((k + s) % 3 == 1 ? VG_RGB(60, 60, 70) : VG_RGB(200, 190, 190));
            spare_head(r.bx + 60 + k * (r.bw - 120) / 3, sy - 26, 24, hc, n->fx_t);
        }
    }
    /* workbench with an endoskeleton arm */
    vg_rect_fill(r.x + 40, r.y + r.h - 200, 300, 26, VG_RGB(70, 56, 44));
    vg_rect_fill(r.x + 60, r.y + r.h - 174, 14, 174, VG_RGB(40, 32, 26));
    vg_rect_fill(r.x + 300, r.y + r.h - 174, 14, 174, VG_RGB(40, 32, 26));
    vg_line_thick((float)(r.x + 100), (float)(r.y + r.h - 214), (float)(r.x + 220), (float)(r.y + r.h - 236), 10, VG_RGB(120, 124, 130));
    vg_circle_fill(r.x + 220, r.y + r.h - 236, 9, VG_RGB(140, 144, 150));
    /* bare bulb */
    vg_line(r.bx + r.bw / 2, r.y, r.bx + r.bw / 2, r.y + 90, VG_RGB(20, 20, 20));
    vg_circle_fill(r.bx + r.bw / 2, r.y + 96, 8, bulb > 0.5f ? VG_RGB(255, 240, 200) : VG_RGB(60, 56, 50));
    if (bulb > 0.5f) vg_glow(r.bx + r.bw / 2, r.y + 120, 420, 320, VG_RGBA(255, 230, 180, 60), true);
    look_init(&look, n, 0.55f * bulb + 0.08f);
    draw_actors(&r, n, CAM_BACKSTAGE, &look);
}

static void draw_cove(const fnwf_night *n, int x, int y, int w, int h)
{
    room r = room_box(x, y, w, h, 0.22f, 0.16f, 0.56f, 0.5f, VG_RGB(36, 26, 52), VG_RGB(30, 24, 34), VG_RGB(12, 10, 16));
    fnwf_look look;
    int stage = n->ai.sonk.stage;
    bool gone = n->ai.sonk.running || n->ai.sonk.attacking || !n->ai.sonk.active;
    int cx = r.bx + r.bw / 2, top = r.by + 30, bottom = r.by + r.bh + 30;
    float open = gone ? 1.0f : (float)stage / 3.0f;
    int half = (int)((float)(r.bw / 2) * (0.08f + 0.85f * open));
    /* the little stage */
    vg_rect_fill(r.bx - 20, bottom - 10, r.bw + 40, 30, VG_RGB(60, 44, 70));
    /* Sonk behind the curtain */
    look_init(&look, n, 0.55f);
    if (n->ai.sonk.active && !gone) {
        vg_clip(cx - half, top, half * 2, bottom - top);
        if (stage == 0) {
            look.eyes_only = true;
            look.light = 0.0f;
        }
        fnwf_draw_char(CHAR_SONK, POSE_STAND, cx + (stage >= 3 ? 30 : 0), bottom + 20, 360 + stage * 20, &look);
        vg_clip_reset();
    }
    /* purple star curtains */
    for (int side = 0; side < 2; side++) {
        int cw = r.bw / 2 - half + 40;
        int cxx = side ? cx + half : cx - half - cw;
        vg_rect_fill(cxx, top - 20, cw, bottom - top + 20, VG_RGB(90, 40, 130));
        for (int f = 0; f < cw; f += 26) vg_rect_fill(cxx + f, top - 20, 10, bottom - top + 20, VG_RGB(70, 30, 104));
        for (int k = 0; k < 5; k++)
            vg_text("★", cxx + 20 + (k * 47) % VG_MAX(1, cw - 30), top + 30 + k * 60, 22, VG_RGBA(255, 230, 120, 170), 0);
    }
    vg_rect_fill(r.bx - 30, top - 40, r.bw + 60, 34, VG_RGB(70, 30, 100));
    /* out of order sign */
    vg_rect_fill(cx - 150, bottom + 40, 300, 46, VG_RGB(200, 190, 160));
    vg_rect_line(cx - 150, bottom + 40, 300, 46, VG_RGB(60, 40, 30));
    vg_text(T(S_OUT_OF_ORDER), cx, bottom + 63, 22, VG_RGB(150, 20, 20), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    {
        fnwf_str s = gone ? S_COVE_3 : (stage == 0 ? S_COVE_EMPTY : (stage == 1 ? S_COVE_1 : S_COVE_2));
        if (!gone && stage >= 3) s = S_COVE_2;
        vg_text(T(s), r.x + 40, r.y + 110, 20, VG_RGB(200, 200, 220), 0);
    }
}

static void draw_hall_cam(const fnwf_night *n, fnwf_cam cam, int x, int y, int w, int h)
{
    bool west = cam == CAM_WEST_HALL;
    room r = room_box(x, y, w, h, 0.4f, 0.28f, 0.2f, 0.3f, VG_RGB(44, 40, 50), VG_RGB(30, 28, 28), VG_RGB(14, 12, 16));
    fnwf_look look;
    float fl = flicker(n->fx_t, west ? 3.0f : 4.0f);
    room_checker(&r, 10, 4, VG_RGB(16, 14, 16), VG_RGB(54, 50, 50));
    /* checker band along the walls */
    vg_quad_fill(V2((float)r.x, (float)(r.y + r.h / 2)), V2((float)r.bx, (float)(r.by + r.bh * 2 / 3)),
                 V2((float)r.bx, (float)(r.by + r.bh * 2 / 3 + 6)), V2((float)r.x, (float)(r.y + r.h / 2 + 40)), VG_RGB(70, 66, 68));
    vg_quad_fill(V2((float)(r.bx + r.bw), (float)(r.by + r.bh * 2 / 3)), V2((float)(r.x + r.w), (float)(r.y + r.h / 2)),
                 V2((float)(r.x + r.w), (float)(r.y + r.h / 2 + 40)), V2((float)(r.bx + r.bw), (float)(r.by + r.bh * 2 / 3 + 6)),
                 VG_RGB(70, 66, 68));
    /* posters */
    vg_quad_fill(V2((float)(r.x + 80), (float)(r.y + 160)), V2((float)(r.x + 200), (float)(r.y + 190)),
                 V2((float)(r.x + 200), (float)(r.y + 330)), V2((float)(r.x + 80), (float)(r.y + 330)),
                 west ? VG_RGB(160, 60, 60) : VG_RGB(60, 90, 160));
    vg_text(west ? "PARTY!" : "PIZZA", r.x + 140, r.y + 260, 22, VG_RGB(240, 230, 200), VG_ALIGN_CENTER);
    /* lights down the hall */
    for (int i = 0; i < 3; i++) {
        float t = (float)i / 3.0f;
        int lx = r.x + r.w / 2, ly = (int)((float)r.y + ((float)r.by - (float)r.y) * t) + 6;
        int lw = (int)(120.0f * (1.0f - t * 0.7f));
        ceiling_lamp(lx, ly, lw, (i == 1 ? fl : 1.0f) * 0.5f, n->fx_t);
    }
    look_init(&look, n, 0.5f * fl + 0.1f);
    if (cam == CAM_WEST_HALL && n->ai.sonk.running) {
        float p = vg_saturate(n->ai.sonk.run_timer / vg_maxf(0.1f, n->ai.sonk.run_duration));
        place(&r, CHAR_SONK, POSE_RUN, -0.1f, 0.1f + p * 0.85f, 1.0f, &look);
    }
    draw_actors(&r, n, cam, &look);
}

static void draw_corner_cam(const fnwf_night *n, fnwf_cam cam, int x, int y, int w, int h)
{
    bool west = cam == CAM_WEST_CORNER;
    room r = room_box(x, y, w, h, west ? 0.55f : 0.15f, 0.2f, 0.3f, 0.5f, VG_RGB(40, 36, 46), VG_RGB(28, 26, 26), VG_RGB(12, 10, 14));
    fnwf_look look;
    float fl = flicker(n->fx_t, west ? 5.0f : 6.0f);
    room_checker(&r, 6, 3, VG_RGB(14, 12, 14), VG_RGB(50, 46, 46));
    /* doorway to the office with an exit sign */
    {
        int dx = r.bx + r.bw / 2 - 60, dy = r.by + 40;
        vg_rect_fill(dx, dy, 120, r.bh - 40, VG_RGB(8, 8, 10));
        vg_rect_frame(dx - 6, dy - 6, 132, r.bh - 34, 6, VG_RGB(60, 56, 52));
        vg_rect_fill(dx + 30, dy - 40, 60, 22, VG_RGB(20, 60, 30));
        vg_text(fnwf_get_lang() == LANG_PT ? "SAÍDA" : "EXIT", dx + 60, dy - 29, 13, VG_RGB(90, 255, 140), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
        vg_glow(dx + 60, dy - 29, 80, 40, VG_RGBA(60, 255, 120, 40), true);
    }
    ceiling_lamp(r.bx + r.bw / 2, r.y + 30, 140, 0.45f * fl, n->fx_t);
    /* a children's drawing taped to the wall */
    vg_rect_fill(west ? r.x + 60 : r.x + r.w - 160, r.y + 200, 90, 70, VG_RGB(210, 204, 190));
    vg_circle_fill(west ? r.x + 105 : r.x + r.w - 115, r.y + 232, 18, west ? VG_RGB(140, 90, 50) : VG_RGB(50, 80, 200));
    look_init(&look, n, 0.45f * fl + 0.1f);
    look.twitch = 0.3f;
    draw_actors(&r, n, cam, &look);
}

static void draw_supply(const fnwf_night *n, int x, int y, int w, int h)
{
    room r = room_box(x, y, w, h, 0.3f, 0.12f, 0.4f, 0.6f, VG_RGB(46, 44, 40), VG_RGB(32, 30, 28), VG_RGB(14, 14, 14));
    fnwf_look look;
    /* shelves with boxes and bottles */
    for (int s = 0; s < 4; s++) {
        int sy = r.by + 40 + s * 90;
        vg_rect_fill(r.bx, sy, r.bw, 8, VG_RGB(90, 84, 70));
        for (int k = 0; k < 5; k++) {
            uint32_t hsh = vg_hash32((uint32_t)(s * 7 + k));
            int bw = 40 + (int)(hsh % 30u), bh = 30 + (int)((hsh >> 8) % 40u);
            vg_color c = (hsh & 1u) ? VG_RGB(140, 110, 70) : VG_RGB(60, 110, 150);
            vg_rect_fill(r.bx + 12 + k * (r.bw - 24) / 5, sy - bh, bw, bh, c);
        }
    }
    /* mop and bucket */
    vg_line_thick((float)(r.x + 150), (float)(r.y + 160), (float)(r.x + 230), (float)(r.y + r.h - 80), 6, VG_RGB(150, 120, 80));
    vg_rect_fill(r.x + 190, r.y + r.h - 120, 110, 90, VG_RGB(200, 190, 50));
    vg_rect_fill(r.x + 190, r.y + r.h - 120, 110, 12, VG_RGB(150, 140, 30));
    ceiling_lamp(r.bx + r.bw / 2, r.y + 20, 80, 0.4f * flicker(n->fx_t, 7.0f), n->fx_t);
    look_init(&look, n, 0.45f);
    draw_actors(&r, n, CAM_SUPPLY, &look);
}

static void draw_vent_cam(const fnwf_night *n, int x, int y, int w, int h)
{
    int cx = x + w / 2, cy = y + h / 2;
    fnwf_look look;
    vg_rect_fill(x, y, w, h, VG_RGB(14, 16, 18));
    /* nested duct sections */
    for (int i = 0; i < 9; i++) {
        float t = 1.0f - (float)i / 9.0f;
        int hw = (int)((float)w * 0.5f * t), hh = (int)((float)h * 0.42f * t);
        vg_rect_fill(cx - hw, cy - hh, hw * 2, hh * 2, vg_shade(VG_RGB(84, 88, 96), 0.25f + 0.75f * t));
        vg_rect_line(cx - hw, cy - hh, hw * 2, hh * 2, VG_RGB(40, 42, 48));
        for (int k = -2; k <= 2; k++) vg_circle_fill(cx + k * hw / 3, cy - hh + 6, VG_MAX(1, (int)(3.0f * t)), VG_RGB(130, 134, 140));
    }
    vg_rect_fill(cx - w / 20, cy - h / 20, w / 10, h / 10, VG_RGB(4, 4, 6));
    vg_line(x, y, cx, cy, VG_RGB(30, 32, 36));
    vg_line(x + w, y, cx, cy, VG_RGB(30, 32, 36));
    vg_line(x, y + h, cx, cy, VG_RGB(30, 32, 36));
    vg_line(x + w, y + h, cx, cy, VG_RGB(30, 32, 36));
    look_init(&look, n, 0.5f);
    look.twitch = 0.5f;
    {
        const fnwf_bot *a = &n->ai.bots[CHAR_ALICE];
        float size = -1.0f, drop = 0.0f;
        if (a->active && a->pos == LOC_VENT) {
            /* crawling toward the camera from deep in the duct */
            float p = a->prev != LOC_VENT && a->transit < WALK_IN_DELAY + WALK_IN
                          ? vg_ease_in_out(vg_saturate((a->transit - WALK_IN_DELAY) / WALK_IN))
                          : 1.0f;
            if (a->transit >= WALK_IN_DELAY || a->prev == LOC_VENT) size = 0.12f + 0.88f * p;
            drop = -0.25f * (1.0f - p);
        } else if (a->active && a->prev == LOC_VENT && a->transit < WALK_OUT) {
            /* passing under the camera, on her way to your office */
            float p = vg_ease_in_out(a->transit / WALK_OUT);
            size = 1.0f + 1.3f * p;
            drop = 0.9f * p;
        }
        if (size > 0.0f) {
            look.t = n->fx_t * 1.6f;
            fnwf_draw_char(CHAR_ALICE, POSE_CRAWL, cx, cy + h / 3 + (int)(drop * (float)h), (int)((float)(h * 2 / 3) * size), &look);
        }
    }
}

void fnwf_room_draw(fnwf_cam cam, const fnwf_night *n, int x, int y, int w, int h)
{
    vg_clip(x, y, w, h);
    switch (cam) {
    case CAM_STAGE: draw_stage(n, x, y, w, h); break;
    case CAM_DINING: draw_dining(n, x, y, w, h); break;
    case CAM_BACKSTAGE: draw_backstage(n, x, y, w, h); break;
    case CAM_COVE: draw_cove(n, x, y, w, h); break;
    case CAM_WEST_HALL:
    case CAM_EAST_HALL: draw_hall_cam(n, cam, x, y, w, h); break;
    case CAM_WEST_CORNER:
    case CAM_EAST_CORNER: draw_corner_cam(n, cam, x, y, w, h); break;
    case CAM_SUPPLY: draw_supply(n, x, y, w, h); break;
    case CAM_VENT: draw_vent_cam(n, x, y, w, h); break;
    default: break;
    }
    vg_clip_reset();
}

/* ── Map ────────────────────────────────────────────────────────────── */

static vg_rect map_button_rect(int i)
{
    return vg_rect_make(MAP_X + g_map[i].x - 20, MAP_Y + g_map[i].y - 12, 40, 24);
}

fnwf_cam fnwf_monitor_hit(int vx, int vy)
{
    for (int i = 0; i < CAM_COUNT; i++)
        if (vg_rect_contains(map_button_rect(i), vx, vy)) return g_map[i].cam;
    return CAM_NONE;
}

static void draw_map(const fnwf_night *n)
{
    const vg_color line = VG_RGBA(120, 255, 160, 200);
    int ox = MAP_X, oy = MAP_Y;
    vg_rect_fill(ox, oy, MAP_W, MAP_H, VG_RGBA(6, 20, 10, 190));
    vg_rect_line(ox, oy, MAP_W, MAP_H, line);
    /* floor plan */
    vg_rect_line(ox + 70, oy + 14, 116, 40, line);    /* stage */
    vg_rect_line(ox + 60, oy + 60, 136, 62, line);    /* dining */
    vg_rect_line(ox + 10, oy + 46, 54, 40, line);     /* backstage */
    vg_rect_line(ox + 10, oy + 104, 54, 38, line);    /* cove */
    vg_rect_line(ox + 76, oy + 122, 28, 116, line);   /* west hall */
    vg_rect_line(ox + 154, oy + 122, 28, 116, line);  /* east hall */
    vg_rect_line(ox + 10, oy + 170, 44, 40, line);    /* supply */
    vg_rect_line(ox + 104, oy + 238, 50, 40, line);   /* office */
    vg_line(ox + 54, oy + 190, ox + 76, oy + 190, line);
    vg_line(ox + 128, oy + 175, ox + 128, oy + 238, VG_RGBA(120, 255, 160, 120)); /* vent duct */
    vg_text(T(S_YOU), ox + 129, oy + 258, 12, VG_RGB(120, 255, 160), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    for (int i = 0; i < CAM_COUNT; i++) {
        vg_rect r = map_button_rect(i);
        bool cur = g_map[i].cam == n->cam;
        bool hover = vg_rect_contains(r, vg_pointer_x(), vg_pointer_y());
        bool blink = cur && vg_fmodf(n->fx_t, 0.8f) < 0.4f;
        vg_rect_fill(r.x, r.y, r.w, r.h, cur ? (blink ? VG_RGB(60, 200, 90) : VG_RGB(30, 120, 50)) : (hover ? VG_RGB(20, 60, 30) : VG_RGB(8, 30, 14)));
        vg_rect_line(r.x, r.y, r.w, r.h, VG_RGB(140, 255, 170));
        vg_text(fnwf_cam_code(g_map[i].cam), r.x + r.w / 2, r.y + r.h / 2, 13, cur ? VG_RGB(10, 20, 10) : VG_RGB(160, 255, 190),
                VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    }
}

/* ── Monitor ────────────────────────────────────────────────────────── */

void fnwf_monitor_draw(const fnwf_night *n)
{
    float e = vg_ease_out_cubic(n->mon_anim);
    int off = (int)((1.0f - e) * (float)(VH - 30));
    int tx, ty;
    if (n->mon_anim <= 0.01f) return;
    vg_translation(&tx, &ty);
    vg_translate(0, off);
    if (n->mon_anim < 0.99f || !n->mon_open) {
        /* the tablet flipping up */
        vg_rect_fill(10, 0, VW - 20, VH, VG_RGB(34, 34, 40));
        vg_rect_fill(30, 20, VW - 60, VH - 40, VG_RGB(8, 12, 10));
        vg_fx_noise(30, 20, VW - 60, VH - 40, 0.25f, fnwf_frame_seed());
        vg_translate(tx, ty);
        return;
    }
    vg_fx_grade_begin(0.45f);
    fnwf_room_draw(n->cam, n, 0, 0, VW, VH);
    /* night-vision grade */
    vg_fx_grade(0, 0, VW, VH, 0.45f, VG_RGB(196, 236, 206), 1.12f);
    if (n->cam_static > 0.0f) {
        vg_fx_noise(0, 0, VW, VH, vg_minf(1.0f, n->cam_static * 2.5f), fnwf_frame_seed());
    } else {
        vg_fx_noise(0, 0, VW, VH, FG->settings.high_quality ? 0.07f : 0.04f, fnwf_frame_seed());
    }
    vg_fx_scanlines(0, 0, VW, VH, 40);
    if (!FG->settings.reduce_flashes && (fnwf_frame_seed() % 53u) == 0u) vg_fx_tear(vg_rng_range(&FG->rng, 0, VH - 60), 40, 14, fnwf_frame_seed());
    /* frame overlay */
    vg_rect_frame(16, 16, VW - 32, VH - 32, 2, VG_RGBA(200, 255, 210, 90));
    {
        char buf[64];
        vg_fmt(buf, sizeof buf, "CAM %s", fnwf_cam_code(n->cam));
        fnwf_text_shadow(buf, 40, 36, 30, VG_RGB(220, 255, 230), 0);
        fnwf_text_shadow(T(fnwf_cam_name(n->cam)), 40, 74, 20, VG_RGB(180, 230, 190), 0);
        if (vg_fmodf(n->fx_t, 1.4f) < 0.9f) {
            int rx = 60 + vg_text_width(buf, 30);
            vg_circle_fill(rx, 52, 8, VG_RGB(230, 40, 40));
            vg_text(T(S_REC), rx + 16, 52, 20, VG_RGB(230, 60, 60), VG_ALIGN_MIDDLE);
        }
    }
    draw_map(n);
    vg_translate(tx, ty);
}
