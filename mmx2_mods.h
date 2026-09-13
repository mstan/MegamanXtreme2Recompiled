#pragma once
typedef struct {
    int widescreen;
    int width;
} MMX2ModSettings;
struct RecompLauncherCModProvider;
const MMX2ModSettings *mmx2_mod_settings(void);
const struct RecompLauncherCModProvider *mmx2_mod_provider(const char *exe_dir);
