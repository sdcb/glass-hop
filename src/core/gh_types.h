#ifndef GH_TYPES_H
#define GH_TYPES_H

#include <stdbool.h>
#include <stdint.h>

#define GH_BOARD_CELLS 121
#define GH_MARBLES_PER_SIDE 10
#define GH_TOTAL_MARBLES 20
#define GH_MAX_PATH_LEN 28
#define GH_MAX_CELL_MOVES 121
#define GH_MAX_PLAYER_MOVES 640
#define GH_MAX_UNDO_HISTORY 512

typedef enum GhSide {
    GH_SIDE_NONE = 0,
    GH_SIDE_PLAYER = 1, /* South camp -> North camp */
    GH_SIDE_AI = 2      /* North camp -> South camp */
} GhSide;

typedef enum GhDifficulty {
    GH_DIFF_EASY = 0,   /* Gentle, friendly companion */
    GH_DIFF_NORMAL = 1, /* Balanced back-and-forth */
    GH_DIFF_HARD = 2    /* Tactical multi-ply Alpha-Beta */
} GhDifficulty;

typedef enum GhWoodTheme {
    GH_WOOD_WALNUT = 0, /* Warm walnut (default) */
    GH_WOOD_MAPLE = 1,  /* Bright warm maple */
    GH_WOOD_BAMBOO = 2  /* Natural bamboo grain */
} GhWoodTheme;

typedef enum GhMarbleColor {
    GH_COLOR_RUBY = 0,     /* Amber ruby red (default player) */
    GH_COLOR_SAPPHIRE = 1, /* Deep ocean sapphire blue (default AI) */
    GH_COLOR_EMERALD = 2,  /* Classic jade/emerald green */
    GH_COLOR_AMBER = 3,    /* Honey amber gold */
    GH_COLOR_AMETHYST = 4, /* Royal amethyst violet */
    GH_COLOR_COUNT = 5
} GhMarbleColor;

typedef enum GhCameraMode {
    GH_CAM_TILTED_3D = 0, /* ~21 deg tabletop tilt (default) */
    GH_CAM_TOP_DOWN = 1   /* Pure overhead orthographic-like view */
} GhCameraMode;

typedef struct GhSettings {
    GhDifficulty difficulty;
    bool long_jump;
    bool ai_first;
    GhCameraMode camera_mode;
    GhWoodTheme wood_theme;
    GhMarbleColor player_color;
    bool sfx_enabled;
    float sfx_volume;
    bool bgm_enabled;
    float bgm_volume;
} GhSettings;

typedef struct GhStats {
    int games_played;
    int games_won;
    int best_win_turns;
    int longest_chain_hops;
} GhStats;

static inline GhSettings gh_settings_default(void) {
    GhSettings s;
    s.difficulty = GH_DIFF_NORMAL;
    s.long_jump = false;
    s.ai_first = false;
    s.camera_mode = GH_CAM_TILTED_3D;
    s.wood_theme = GH_WOOD_WALNUT;
    s.player_color = GH_COLOR_RUBY;
    s.sfx_enabled = true;
    s.sfx_volume = 0.85f;
    s.bgm_enabled = true;
    s.bgm_volume = 0.36f;
    return s;
}

static inline GhMarbleColor gh_ai_color_for_player(GhMarbleColor player_color) {
    if (player_color == GH_COLOR_SAPPHIRE) {
        return GH_COLOR_RUBY;
    }
    return GH_COLOR_SAPPHIRE;
}

static inline GhSide gh_other_side(GhSide side) {
    if (side == GH_SIDE_PLAYER) return GH_SIDE_AI;
    if (side == GH_SIDE_AI) return GH_SIDE_PLAYER;
    return GH_SIDE_NONE;
}

#endif /* GH_TYPES_H */
