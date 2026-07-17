/*
 * extras.c -- Megaman Xtreme 2 game-specific hooks
 *
 * Currently: the opt-in WIDESCREEN module.
 * Requires a widescreen-capable runtime (gb_widescreen.h); when built against
 * an older runtime the widescreen hooks compile out and this file only
 * provides the game name.
 *
 * Bindings (docs/WIDESCREEN.md in the engine repo, from the generated-C RE):
 *   0xCA08/09  camera X world (16-bit), SCX = low byte via 0xCAE0 shadow
 *   0xC200     shadow OAM page (OAM DMA source 0xC2)
 *   0xCB80/81  current draw object's 16-bit screen X (raw OAM domain: +8
 *              biased low byte gets per-tile offsets added by func_1320)
 *   00:34ea    ADD A,$40   left slack of the shared on-screen test func_34d6
 *   00:34f2    SUB $38     low byte of the 0x138 right bound of func_34d6
 * func_34d6 gates draw-skip, despawn AND buster shots, so widening these two
 * immediates widens culling for everything at once. Spawns stay vanilla
 * (column-streaming driven) — SMB "native spawns + wide culling" policy.
 */
#include "game_extras.h"
#include "gbrt.h"
#include "ppu.h"

#if defined(__has_include)
#  if __has_include("gb_widescreen.h")
#    include "gb_widescreen.h"
#    define MMX2_HAS_WS 1
#  endif
#endif

#include <stdio.h>

const char *game_get_name(void) { return "Megaman Xtreme 2"; }

#ifdef MMX2_HAS_WS

static uint32_t s_ws_left = 0;
static uint32_t s_ws_right = 0;
static int s_ws_bg_rom_bank = -1;
static int s_ws_bg_best_bank = -1;
static int s_ws_bg_best_bad = 1000000;

#define MMX2_WRAM_BANK_SIZE 0x1000u
#define MMX2_VRAM_BANK_SIZE 0x2000u

/* Faithful host clone of func_0ab1's expanded-map lookup. Coordinates are
 * 16-pixel metatiles. Bank 5 contains a DA00 page table and the selected
 * D000-DFFF map pages. */
static int mmx2_rom_byte(struct GBContext *ctx, int bank, uint16_t addr,
                         uint8_t *out);

static int mmx2_bg_meta_id(struct GBContext *ctx, int bank, uint16_t mx,
                           uint16_t my, uint8_t *out_id) {
    uint8_t xl = (uint8_t)mx;
    uint8_t xh = (uint8_t)(mx >> 8);
    uint8_t yl = (uint8_t)my;
    uint8_t yh = (uint8_t)(my >> 8);
    uint8_t page_index = (uint8_t)((yl & 0xF0u) + ((xl & 0xF0u) >> 4) +
                                   ((yh & 0xF0u) >> 4) + xh);
    uint8_t offset = (uint8_t)(((yl & 0x0Fu) << 4) + (xl & 0x0Fu));
    uint8_t page = ctx->wram[5u * MMX2_WRAM_BANK_SIZE + 0x0A00u + page_index];
    if (page >= 0x40u && page <= 0x7Fu) {
        return mmx2_rom_byte(ctx, bank,
                             (uint16_t)(((uint16_t)page << 8) | offset), out_id);
    } else if (page >= 0xC0u && page <= 0xCFu) {
        *out_id = ctx->wram[((uint32_t)(page - 0xC0u) << 8) + offset];
    } else if (page >= 0xD0u && page <= 0xDFu) {
        *out_id = ctx->wram[5u * MMX2_WRAM_BANK_SIZE +
                            ((uint32_t)(page - 0xD0u) << 8) + offset];
    } else {
        return 0;
    }
    return 1;
}

static int mmx2_rom_byte(struct GBContext *ctx, int bank, uint16_t addr,
                         uint8_t *out) {
    uint32_t off;
    if (bank <= 0 || addr < 0x4000 || addr >= 0x8000) return 0;
    off = (uint32_t)bank * 0x4000u + (uint32_t)(addr - 0x4000u);
    if (off >= ctx->rom_size) return 0;
    *out = ctx->rom[off];
    return 1;
}

static int mmx2_bg_block(struct GBContext *ctx, int bank, uint16_t mx,
                         uint16_t my, uint8_t tile[4], uint8_t attr[4]) {
    uint8_t id;
    if (!mmx2_bg_meta_id(ctx, bank, mx, my, &id)) return 0;
    for (int i = 0; i < 4; i++) {
        if (!mmx2_rom_byte(ctx, bank, (uint16_t)(0x4000 + i * 0x100 + id),
                           &tile[i]) ||
            !mmx2_rom_byte(ctx, bank, (uint16_t)(0x4400 + i * 0x100 + id),
                           &attr[i])) return 0;
    }
    return 1;
}

static uint16_t mmx2_bg_cell(uint16_t mx, uint16_t my) {
    return (uint16_t)(0x1800u + (((uint16_t)(my & 0x0Fu) * 2u) * 32u) +
                      ((uint16_t)(mx & 0x0Fu) * 2u));
}

static int mmx2_bg_mismatches(struct GBContext *ctx, int bank,
                              uint16_t cam_mx, uint16_t cam_my) {
    int best_edge = 1000000;
    const int edge_x[2] = {-1, 11};
    for (int edge = 0; edge < 2; edge++) {
        int bad = 0;
        for (int y = -1; y <= 9; y++) {
            int x = edge_x[edge];
            uint8_t tile[4], attr[4];
            uint16_t cell;
            if (!mmx2_bg_block(ctx, bank, (uint16_t)(cam_mx + x),
                               (uint16_t)(cam_my + y), tile, attr)) return 1000000;
            cell = mmx2_bg_cell((uint16_t)(cam_mx + x),
                                (uint16_t)(cam_my + y));
            if (ctx->vram[cell] != tile[0]) bad++;
            if (ctx->vram[cell + 1] != tile[1]) bad++;
            if (ctx->vram[cell + 32] != tile[2]) bad++;
            if (ctx->vram[cell + 33] != tile[3]) bad++;
            if (ctx->vram[MMX2_VRAM_BANK_SIZE + cell] != attr[0]) bad++;
            if (ctx->vram[MMX2_VRAM_BANK_SIZE + cell + 1] != attr[1]) bad++;
            if (ctx->vram[MMX2_VRAM_BANK_SIZE + cell + 32] != attr[2]) bad++;
            if (ctx->vram[MMX2_VRAM_BANK_SIZE + cell + 33] != attr[3]) bad++;
        }
        if (bad < best_edge) best_edge = bad;
    }
    return best_edge;
}

static int mmx2_bg_find_bank(struct GBContext *ctx, uint16_t cam_mx,
                             uint16_t cam_my) {
    int banks = (int)(ctx->rom_size / 0x4000u);
    int best_bank = -1;
    int best_bad = 1000000;
    if (s_ws_bg_rom_bank > 0 &&
        mmx2_bg_mismatches(ctx, s_ws_bg_rom_bank, cam_mx, cam_my) == 0)
        return s_ws_bg_rom_bank;
    for (int bank = 1; bank < banks; bank++) {
        int bad = mmx2_bg_mismatches(ctx, bank, cam_mx, cam_my);
        if (bad < best_bad) {
            best_bad = bad;
            best_bank = bank;
        }
        if (bad == 0) break;
    }
    s_ws_bg_best_bank = best_bank;
    s_ws_bg_best_bad = best_bad;
    return best_bad == 0 ? best_bank : -1;
}

/* X6-style widened-window refill, run once before scanline-0 margins. The
 * native interior must match the clone exactly before any write is trusted;
 * menus, transitions, unsupported layers, or a wrong ROM bank therefore
 * remain pillarboxed instead of receiving guessed tiles. */
void game_extended_view_update(struct GBContext *ctx) {
    GBPPU *ppu = ctx ? (GBPPU *)ctx->ppu : NULL;
    uint16_t camera_x;
    uint16_t camera_y;
    uint16_t cam_mx;
    uint16_t cam_my;
    int bank;
    static int s_last_gate = -1;

    if (!ppu || !(ppu->lcdc & LCDC_LCD_ENABLE) ||
        (ppu->lcdc & LCDC_BG_TILEMAP)) {
        g_gbws_pillarbox = 1;
        return;
    }

    camera_x = (uint16_t)(ctx->wram[0x0A08] |
                           ((uint16_t)ctx->wram[0x0A09] << 8));
    camera_y = (uint16_t)(ctx->wram[0x0A05] |
                           ((uint16_t)ctx->wram[0x0A06] << 8));
    cam_mx = (uint16_t)(camera_x >> 4);
    cam_my = (uint16_t)(camera_y >> 4);
    bank = mmx2_bg_find_bank(ctx, cam_mx, cam_my);
    if (bank < 0) {
        g_gbws_pillarbox = 1;
        if (s_last_gate != 0) {
            fprintf(stderr,
                    "[MMX2-WS] BG refill validation failed; pillarboxing "
                    "(best bank %d, %d mismatches, camera %u,%u)\n",
                    s_ws_bg_best_bank, s_ws_bg_best_bad,
                    (unsigned)cam_mx, (unsigned)cam_my);
            s_last_gate = 0;
        }
        return;
    }

    s_ws_bg_rom_bank = bank;
    g_gbws_pillarbox = 0;
    if (s_last_gate != 1) {
        fprintf(stderr,
                "[MMX2-WS] BG refill validated (ROM bank %02X); margins open\n",
                bank);
        s_last_gate = 1;
    }
}

int game_extended_view_bg_tile(struct GBContext *ctx, int screen_x,
                               uint8_t scanline, uint8_t *tile,
                               uint8_t *attr) {
    int world_x;
    int world_y;
    uint16_t camera_x;
    uint16_t camera_y;
    uint8_t tiles[4], attrs[4];
    int quadrant;

    if (!ctx || s_ws_bg_rom_bank < 0 || !tile || !attr) return -1;
    camera_x = (uint16_t)(ctx->wram[0x0A08] |
                           ((uint16_t)ctx->wram[0x0A09] << 8));
    camera_y = (uint16_t)(ctx->wram[0x0A05] |
                           ((uint16_t)ctx->wram[0x0A06] << 8));
    world_x = (int)camera_x + screen_x;
    world_y = (int)camera_y + (int)scanline;
    if (world_x < 0 || world_y < 0) return -1;
    if (!mmx2_bg_block(ctx, s_ws_bg_rom_bank,
                       (uint16_t)(world_x >> 4),
                       (uint16_t)(world_y >> 4), tiles, attrs)) return -1;
    quadrant = ((world_y & 8) ? 2 : 0) + ((world_x & 8) ? 1 : 0);
    *tile = tiles[quadrant];
    *attr = attrs[quadrant];
    return 1;
}

/* ---- Sidecar context publish ----
 * The game writes the current draw object's screen X (16-bit, raw OAM
 * domain) to 0xCB80 (lo) / 0xCB81 (hi) right before the metasprite writer
 * emits shadow-OAM entries as lo + per-tile offset. Publish that pair as the
 * unwrap context; the plausibility window in gb_ws_sidecar_track rejects
 * writes that don't belong to this object (HUD/cleared slots). */
static void mmx2_wram_write_hook(struct GBContext *ctx, uint16_t addr, uint8_t val) {
    uint8_t lo, hi;
    (void)val;
    if (addr != 0xCB80 && addr != 0xCB81) return;
    lo = ctx->wram[0x0B80];
    hi = ctx->wram[0x0B81];
    gb_ws_publish_obj_context((int)(int16_t)(uint16_t)((hi << 8) | lo) - 8, lo);
}

/* ---- Cull-bound widening (config-declared [[imm_override]] sites) ---- */
static uint8_t mmx2_imm_override(struct GBContext *ctx, uint8_t bank,
                                 uint16_t pc, uint8_t orig) {
    (void)ctx;
    if (bank == 0x00 && pc == 0x34EA && orig == 0x40) {
        /* relX left slack: -0x40 -> -(0x40 + extra_left) */
        uint32_t v = 0x40u + s_ws_left;
        return (uint8_t)(v > 0xFFu ? 0xFFu : v);
    }
    if (bank == 0x00 && pc == 0x34F2 && orig == 0x38) {
        /* window width low byte: 0x138 -> 0x138 + extra_left + extra_right
         * (no carry into the SBC $01 high byte for extras <= 0xC7 total). */
        uint32_t v = 0x38u + s_ws_left + s_ws_right;
        return (uint8_t)(v > 0xFFu ? 0xFFu : v);
    }
    return orig;
}

uint16_t game_max_view_width(void) { return GB_WS_MAX_VIEW_WIDTH; }

void game_extended_view_init(struct GBContext *ctx,
                             uint32_t extra_left, uint32_t extra_right) {
    (void)ctx;
    s_ws_left = extra_left;
    s_ws_right = extra_right;

    /* OAM X16 sidecar: shadow OAM lives at 0xC200. */
    g_gbws_shadow_oam_page = 0xC2;
    g_gbws_oam_sidecar = 1;

    /* Context publish from the draw-origin globals. */
    g_gbws_watch_lo = 0xCB80;
    g_gbws_watch_hi = 0xCB81;
    g_gbws_wram_write_hook = mmx2_wram_write_hook;

    /* Widen the shared on-screen window (draw/despawn/shots). */
    gbrt_imm_override_hook = mmx2_imm_override;

    /* game_extended_view_update opens this only after its native-map clone
     * validates exactly for the current scene. */
    g_gbws_pillarbox = 1;

    fprintf(stderr, "[MMX2-WS] widescreen module installed (+%u left, +%u right)\n",
            (unsigned)extra_left, (unsigned)extra_right);
}

#endif /* MMX2_HAS_WS */
