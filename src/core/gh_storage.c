#include "core/gh_storage.h"
#include "core/gh_math.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *find_json_key(const char *buf, const char *key) {
    char pattern[64];
    int n = snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    if (n <= 0 || n >= (int)sizeof(pattern)) return NULL;
    const char *p = strstr(buf, pattern);
    if (!p) return NULL;
    p += n;
    while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    if (*p != ':') return NULL;
    p++;
    while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

static bool parse_int(const char *buf, const char *key, int *out_val) {
    const char *p = find_json_key(buf, key);
    if (!p) return false;
    char *end = NULL;
    long v = strtol(p, &end, 10);
    if (end == p) return false;
    *out_val = (int)v;
    return true;
}

static bool parse_float(const char *buf, const char *key, float *out_val) {
    const char *p = find_json_key(buf, key);
    if (!p) return false;
    char *end = NULL;
    float v = strtof(p, &end);
    if (end == p) return false;
    *out_val = v;
    return true;
}

static bool parse_bool(const char *buf, const char *key, bool *out_val) {
    const char *p = find_json_key(buf, key);
    if (!p) return false;
    if (strncmp(p, "true", 4) == 0) { *out_val = true; return true; }
    if (strncmp(p, "false", 5) == 0) { *out_val = false; return true; }
    return false;
}

bool gh_storage_load(const char *path, GhSettings *settings, GhStats *stats) {
    if (settings) *settings = gh_settings_default();
    if (stats) memset(stats, 0, sizeof(*stats));
    if (!path) return false;

    FILE *f = fopen(path, "rb");
    if (!f) return false;

    char buf[4096];
    size_t len = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[len] = '\0';

    if (settings) {
        int iv = 0;
        float fv = 0.0f;
        bool bv = false;
        if (parse_int(buf, "difficulty", &iv) && iv >= GH_DIFF_EASY && iv <= GH_DIFF_HARD) {
            settings->difficulty = (GhDifficulty)iv;
        }
        if (parse_bool(buf, "long_jump", &bv)) settings->long_jump = bv;
        if (parse_bool(buf, "ai_first", &bv)) settings->ai_first = bv;
        if (parse_int(buf, "camera_mode", &iv) && iv >= GH_CAM_TILTED_3D && iv <= GH_CAM_TOP_DOWN) {
            settings->camera_mode = (GhCameraMode)iv;
        }
        if (parse_int(buf, "wood_theme", &iv) && iv >= GH_WOOD_WALNUT && iv <= GH_WOOD_BAMBOO) {
            settings->wood_theme = (GhWoodTheme)iv;
        }
        if (parse_int(buf, "player_color", &iv) && iv >= 0 && iv < GH_COLOR_COUNT) {
            settings->player_color = (GhMarbleColor)iv;
        }
        if (parse_bool(buf, "sfx_enabled", &bv)) settings->sfx_enabled = bv;
        if (parse_float(buf, "sfx_volume", &fv)) settings->sfx_volume = gh_clampf(fv, 0.0f, 1.0f);
        if (parse_bool(buf, "bgm_enabled", &bv)) settings->bgm_enabled = bv;
        if (parse_float(buf, "bgm_volume", &fv)) settings->bgm_volume = gh_clampf(fv, 0.0f, 1.0f);
    }

    if (stats) {
        int iv = 0;
        if (parse_int(buf, "games_played", &iv) && iv >= 0) stats->games_played = iv;
        if (parse_int(buf, "games_won", &iv) && iv >= 0) stats->games_won = iv;
        if (parse_int(buf, "best_win_turns", &iv) && iv >= 0) stats->best_win_turns = iv;
        if (parse_int(buf, "longest_chain_hops", &iv) && iv >= 0) stats->longest_chain_hops = iv;
    }

    return true;
}

bool gh_storage_save(const char *path, const GhSettings *settings, const GhStats *stats) {
    if (!path || !settings || !stats) return false;
    FILE *f = fopen(path, "wb");
    if (!f) return false;

    fprintf(
        f,
        "{\n"
        "  \"settings\": {\n"
        "    \"difficulty\": %d,\n"
        "    \"long_jump\": %s,\n"
        "    \"ai_first\": %s,\n"
        "    \"camera_mode\": %d,\n"
        "    \"wood_theme\": %d,\n"
        "    \"player_color\": %d,\n"
        "    \"sfx_enabled\": %s,\n"
        "    \"sfx_volume\": %.3f,\n"
        "    \"bgm_enabled\": %s,\n"
        "    \"bgm_volume\": %.3f\n"
        "  },\n"
        "  \"stats\": {\n"
        "    \"games_played\": %d,\n"
        "    \"games_won\": %d,\n"
        "    \"best_win_turns\": %d,\n"
        "    \"longest_chain_hops\": %d\n"
        "  }\n"
        "}\n",
        (int)settings->difficulty,
        settings->long_jump ? "true" : "false",
        settings->ai_first ? "true" : "false",
        (int)settings->camera_mode,
        (int)settings->wood_theme,
        (int)settings->player_color,
        settings->sfx_enabled ? "true" : "false",
        settings->sfx_volume,
        settings->bgm_enabled ? "true" : "false",
        settings->bgm_volume,
        stats->games_played,
        stats->games_won,
        stats->best_win_turns,
        stats->longest_chain_hops
    );

    fclose(f);
    return true;
}
