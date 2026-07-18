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
 * func_34d6's vanilla object window is relX in [-64,+248), which already
 * covers the complete 256-pixel view [-48,+208) with guard room. Keep it
 * vanilla: widening it further needlessly raises active-object/OAM pressure.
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

/* CRC32 of roms/Megaman Xtreme 2 (U) [C][!].gbc — the ROM this project is
 * recompiled from (the launcher gates the loaded ROM against this). */
uint32_t game_get_expected_crc32(void) { return 0x8FEDB6D8u; }

#ifdef MMX2_HAS_WS

static int s_ws_bg_rom_bank = -1;
static int s_ws_bg_best_bank = -1;
static int s_ws_bg_best_bad = 1000000;
static uint16_t s_ws_camera_x = 0;
static uint16_t s_ws_camera_y = 0;

/* func_278c is the lightweight projectile/effect viewport test. It accepts
 * camera-relative X in [0,160) and Y in [0,144), returning A=0 when visible
 * and A=0xff otherwise. Normal X-buster shots call it and therefore retire
 * at the native edge; charged shots use a different update path.
 *
 * In an armed, validated wide frame, the 00:278c dispatcher entry rescues
 * only objects that are outside the native horizontal rectangle but inside
 * the extended rectangle. Handling the entry gives the hook the stable
 * object-page register before the native test uses it as scratch. Native-
 * rectangle objects, vertical rejects, objects outside the wide view, and
 * every native-width run continue through the original ROM code unchanged. */
#define MMX2_PROJECTILE_CULL_ENTRY 0x278cu

static int mmx2_ws_rescue_projectile_cull(struct GBContext *ctx) {
    uint16_t object_x, object_y, camera_x, camera_y;
    int rel_x, rel_y;
    uint16_t base;

    /* MMX2 keeps the player object in WRAM but uses enabled cartridge RAM
     * pages (notably B0 for X-buster shots) for several effect objects. */
    if (!ctx || !g_gbws_active || g_gbws_pillarbox ||
        ctx->d < 0xA0u || ctx->d > 0xDFu) return 0;

    base = (uint16_t)((uint16_t)ctx->d << 8);
    object_x = (uint16_t)(gb_read8(ctx, (uint16_t)(base + 8u)) |
                          ((uint16_t)gb_read8(ctx, (uint16_t)(base + 9u)) << 8));
    object_y = (uint16_t)(gb_read8(ctx, (uint16_t)(base + 5u)) |
                          ((uint16_t)gb_read8(ctx, (uint16_t)(base + 6u)) << 8));
    camera_x = (uint16_t)(ctx->wram[0x0A08] |
                          ((uint16_t)ctx->wram[0x0A09] << 8));
    camera_y = (uint16_t)(ctx->wram[0x0A05] |
                          ((uint16_t)ctx->wram[0x0A06] << 8));
    rel_x = (int)(int16_t)(uint16_t)(object_x - camera_x);
    rel_y = (int)(int16_t)(uint16_t)(object_y - camera_y);

    if ((rel_x >= 0 && rel_x < 160) || rel_x < -g_gbws_extra_left ||
        rel_x >= 160 + g_gbws_extra_right || rel_y < 0 || rel_y >= 144)
        return 0;

    /* Reproduce the successful func_278c result. The coordinate-test path
     * through 27ba consumes 224 cycles and leaves BC holding relative Y and
     * L at CA06; the original 27bc-27c1 tail consumes the remaining 40. */
    ctx->b = (uint8_t)((uint16_t)rel_y >> 8);
    ctx->c = (uint8_t)rel_y;
    ctx->l = 0x06;
    ctx->pc = 0x27bc;
    gb_tick(ctx, 224);
    ctx->pc = 0x27be;
    gb_tick(ctx, 12);
    ctx->a = gb_read8(ctx, 0xFFA2);
    ctx->d = ctx->a;
    ctx->pc = 0x27bf;
    gb_tick(ctx, 4);
    ctx->h = ctx->d;
    ctx->pc = 0x27c0;
    gb_tick(ctx, 4);
    gb_xor8(ctx, ctx->a);
    ctx->pc = 0x27c1;
    gb_tick(ctx, 4);
    gb_ret(ctx);
    gb_tick(ctx, 16);
    return 1;
}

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
    /* Synthetic margins are drawn scanline-by-scanline after the native dot
     * stream. Keep one coherent camera for the whole frame; re-reading these
     * guest fields in every tile callback tears moving margins into vertical
     * slivers when the game advances the camera mid-frame. */
    s_ws_camera_x = camera_x;
    s_ws_camera_y = camera_y;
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
    camera_x = s_ws_camera_x;
    camera_y = s_ws_camera_y;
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
 * Full-coordinate draw paths write 0xCB80 (lo), then 0xCB81 (hi), before the
 * metasprite writer emits shadow-OAM entries as lo + per-tile offset. Other
 * paths (including X during normal motion) update only 0xCB80 and deliberately
 * leave the old high byte alone because native OAM consumes only the low byte.
 *
 * A low-byte write therefore starts, but does not prove, a new 16-bit context:
 * invalidate immediately and publish only if a following high-byte write
 * completes the pair. Low-only draws safely use the sidecar's vanilla-byte
 * fallback instead of inheriting another object's 00/01/FF high byte and
 * moving the whole metasprite by +/-256 pixels. */
static void mmx2_wram_write_hook(struct GBContext *ctx, uint16_t addr, uint8_t val) {
    uint8_t lo, hi;
    (void)val;
    if (addr == 0xCB80) {
        gb_ws_invalidate_obj_context();
        return;
    }
    if (addr != 0xCB81) return;
    lo = ctx->wram[0x0B80];
    hi = ctx->wram[0x0B81];
    gb_ws_publish_obj_context((int)(int16_t)(uint16_t)((hi << 8) | lo) - 8, lo);
}

uint16_t game_max_view_width(void) { return GB_WS_MAX_VIEW_WIDTH; }

int game_dispatch_override(struct GBContext *ctx, uint16_t addr) {
    if (addr == MMX2_PROJECTILE_CULL_ENTRY)
        return mmx2_ws_rescue_projectile_cull(ctx);
    return 0;
}

void game_extended_view_init(struct GBContext *ctx,
                             uint32_t extra_left, uint32_t extra_right) {
    (void)ctx;
    /* OAM X16 sidecar: shadow OAM lives at 0xC200. */
    g_gbws_shadow_oam_page = 0xC2;
    g_gbws_oam_sidecar = 1;

    /* Context publish from the draw-origin globals. */
    g_gbws_watch_lo = 0xCB80;
    g_gbws_watch_hi = 0xCB81;
    g_gbws_wram_write_hook = mmx2_wram_write_hook;

    /* game_extended_view_update opens this only after its native-map clone
     * validates exactly for the current scene. */
    g_gbws_pillarbox = 1;

    fprintf(stderr, "[MMX2-WS] widescreen module installed (+%u left, +%u right)\n",
            (unsigned)extra_left, (unsigned)extra_right);
}

#endif /* MMX2_HAS_WS */
