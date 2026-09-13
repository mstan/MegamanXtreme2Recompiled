/* Built-in feature provider: the same launcher contract used by Super Metroid. */
#include "mmx2_mods.h"
#include "recomp_launcher.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

static MMX2ModSettings settings;
static int loaded;
static char config_path[1024], error[160];
static const char *const aspects[] = {"Fit", "16:9", "21:9", "32:9"};
static const int widths[] = {-1, 256, 336, 512};
#define PACKAGE "mmx2-adaptive-widescreen"
#define FEATURE "adaptive-widescreen"
#define COPY(field, text) snprintf(field, sizeof(field), "%s", text)

static int valid_width(int width) { return width == -1 || (width >= 160 && width <= 4096); }
static void load(const char *base) {
    if (loaded) return;
    loaded = 1;
    settings = (MMX2ModSettings){0, -1, 0};
    snprintf(config_path, sizeof(config_path), "%s%smmx2-mods.ini", base ? base : "",
             base && base[0] && base[strlen(base)-1] != '/' && base[strlen(base)-1] != '\\' ? "/" : "");
    FILE *f = fopen(config_path, "r");
    if (f) {
        char line[256], key[64]; int value;
        while (fgets(line, sizeof(line), f)) {
            if (sscanf(line, " %63[^= \t] = %d", key, &value) != 2) continue;
            if (!strcmp(key, "AdaptiveWidescreen") && (value == 0 || value == 1)) settings.widescreen = value;
            if (!strcmp(key, "Width") && valid_width(value)) settings.width = value;
            if (!strcmp(key, "Interpolation") && (value == 0 || value == 1)) settings.interpolation = value;
        }
        fclose(f);
    }
    /* Explicit CLI/test overrides seed the UI. Its checkbox remains authoritative:
     * load runs once, so game init never overwrites the user's staged selection. */
    const char *aspect = getenv("MMX2_WIDESCREEN");
    if (aspect && aspect[0]) {
        if (!strcmp(aspect, "off")) settings.widescreen = 0;
        else {
            int width = 0;
            if (!strcmp(aspect, "fit") || !strcmp(aspect, "Fit")) width = -1;
            for (int i = 1; i < 4; i++) if (!strcmp(aspect, aspects[i])) width = widths[i];
            if (!width) width = atoi(aspect);
            if (valid_width(width)) { settings.width = width; settings.widescreen = 1; }
        }
    }
    const char *smooth = getenv("MMX2_INTERPOLATE");
    if (smooth && smooth[0]) settings.interpolation = atoi(smooth) != 0;
}
const MMX2ModSettings *mmx2_mod_settings(void) {
    if (!loaded) {
        char *base = SDL_GetBasePath();
        load(base);
        SDL_free(base);
    }
    return &settings;
}
static int identity(const char *package, const char *feature) {
    return package && feature && !strcmp(package, PACKAGE) && !strcmp(feature, FEATURE);
}
static int count(void *ctx) { (void)ctx; return 1; }
static int package_get(void *ctx, int index, RecompLauncherCModPackage *out) {
    (void)ctx;
    if (!out || index != 0) return 0;
    memset(out, 0, sizeof(*out));
    COPY(out->id, PACKAGE); COPY(out->name, "Adaptive widescreen"); COPY(out->version, "1");
    COPY(out->author, "Mega Man Xtreme 2 Recomp contributors");
    COPY(out->description, "Expand the world view, enemy range and HUD to your window.");
    out->enabled = settings.widescreen;
    return 1;
}
static int feature_get(void *ctx, int index, RecompLauncherCModFeature *out) {
    (void)ctx;
    if (!out || index != 0) return 0;
    memset(out, 0, sizeof(*out));
    COPY(out->id, FEATURE); COPY(out->package_id, PACKAGE);
    COPY(out->package_name, "Adaptive widescreen"); COPY(out->package_version, "1");
    COPY(out->name, "Adaptive widescreen"); COPY(out->group, "Presentation");
    COPY(out->author, "Mega Man Xtreme 2 Recomp contributors");
    COPY(out->description, "Render a wider world with adaptive enemy spawning, bounded cameras and HUD anchoring.");
    COPY(out->status, settings.widescreen ? "Enabled" : "Disabled");
    out->enabled = settings.widescreen; out->option_count = 2;
    return 1;
}
static int option_get(void *ctx, const char *package, const char *feature,
                      int index, RecompLauncherCModOption *out) {
    (void)ctx;
    if (!out || !identity(package, feature) || index < 0 || index > 1) return 0;
    memset(out, 0, sizeof(*out)); out->step = 1;
    if (index == 0) {
        out->type = RECOMP_MOD_OPTION_CHOICE; out->choice_count = 4;
        COPY(out->id, "aspect"); COPY(out->label, "Aspect ratio");
        COPY(out->description, "Fit follows the window, including 32:9 and wider.");
        COPY(out->value, "Fit"); COPY(out->default_value, "Fit");
        for (int i = 0; i < 4; i++) if (settings.width == widths[i]) COPY(out->value, aspects[i]);
    } else {
        out->type = RECOMP_MOD_OPTION_BOOLEAN;
        COPY(out->id, "interpolation"); COPY(out->label, "Smooth motion (experimental)");
        COPY(out->description, "Add interpolated presentations up to 120 Hz without changing game timing.");
        COPY(out->value, settings.interpolation ? "true" : "false"); COPY(out->default_value, "false");
    }
    return 1;
}
static int choice_get(void *ctx, const char *package, const char *feature,
                      const char *option, int index, RecompLauncherCModChoice *out) {
    (void)ctx;
    if (!out || !identity(package, feature) || !option || strcmp(option, "aspect") || index < 0 || index >= 4) return 0;
    memset(out, 0, sizeof(*out)); COPY(out->value, aspects[index]);
    COPY(out->label, index ? aspects[index] : "Fit to window"); return 1;
}
static int enable(void *ctx, const char *package, const char *feature, int enabled) {
    (void)ctx;
    if (!identity(package, feature)) return 0;
    settings.widescreen = enabled != 0; return 1;
}
static int set_option(void *ctx, const char *package, const char *feature,
                      const char *option, const char *value) {
    (void)ctx;
    if (!identity(package, feature) || !option || !value) return 0;
    if (!strcmp(option, "aspect")) {
        for (int i = 0; i < 4; i++) if (!strcmp(value, aspects[i])) { settings.width = widths[i]; return 1; }
    } else if (!strcmp(option, "interpolation")) {
        if (!strcmp(value, "true") || !strcmp(value, "1")) { settings.interpolation = 1; return 1; }
        if (!strcmp(value, "false") || !strcmp(value, "0")) { settings.interpolation = 0; return 1; }
    }
    return 0;
}
static int commit(void *ctx, const char *image) {
    (void)ctx; (void)image; error[0] = 0;
    char temporary[1050]; snprintf(temporary, sizeof(temporary), "%s.tmp", config_path);
    FILE *f = fopen(temporary, "w");
    int ok = f && fprintf(f, "[Mods]\nAdaptiveWidescreen=%d\nWidth=%d\nInterpolation=%d\n",
                         settings.widescreen, settings.width, settings.interpolation) > 0;
    if (f && fclose(f) != 0) ok = 0;
    if (ok) {
#ifdef _WIN32
        ok = MoveFileExA(temporary, config_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
        ok = rename(temporary, config_path) == 0;
#endif
    }
    if (!ok) COPY(error, "Unable to save mmx2-mods.ini");
    return ok;
}
static const char *last_error(void *ctx) { (void)ctx; return error; }
const RecompLauncherCModProvider *mmx2_mod_provider(const char *exe_dir) {
    static RecompLauncherCModProvider provider;
    load(exe_dir);
    memset(&provider, 0, sizeof(provider));
    provider.package_count = count; provider.package_get = package_get;
    provider.feature_count = count; provider.feature_get = feature_get;
    provider.feature_option_get = option_get; provider.feature_choice_get = choice_get;
    provider.feature_enable = enable; provider.feature_set_option = set_option;
    provider.commit = commit; provider.last_error = last_error;
    provider.archive_extension = ".gbcmod";
    provider.archive_description = "Game Boy Color mod package (.gbcmod)";
    return &provider;
}
