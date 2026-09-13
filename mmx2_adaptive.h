#pragma once
#include <stdint.h>
struct GBContext;
void mmx2_adaptive_init(struct GBContext *ctx);
int mmx2_adaptive_debug(const char *cmd, int id, const char *json);
