#include "game_extras.h"
#include "mmx2_adaptive.h"
const char *game_get_name(void) { return "Mega Man Xtreme 2 - Adaptive"; }
uint32_t game_get_expected_crc32(void) { return 0x8FEDB6D8u; }
void game_on_init(struct GBContext *ctx) { mmx2_adaptive_init(ctx); }
int game_handle_debug_cmd(const char *cmd, int id, const char *json) { return mmx2_adaptive_debug(cmd,id,json); }
