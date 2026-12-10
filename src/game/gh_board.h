#ifndef GH_BOARD_H
#define GH_BOARD_H

#include "core/gh_math.h"
#include "core/gh_types.h"

#define GH_DIR_COUNT 6
#define GH_CELL_SPACING 1.0f
#define GH_MARBLE_RADIUS 0.415f
#define GH_BOARD_TOP_Y 0.0f

typedef enum GhCamp {
    GH_CAMP_CENTER = 0,
    GH_CAMP_SOUTH = 1, /* Player home (AI target) */
    GH_CAMP_NORTH = 2, /* AI home (Player target) */
    GH_CAMP_NE = 3,
    GH_CAMP_SE = 4,
    GH_CAMP_SW = 5,
    GH_CAMP_NW = 6
} GhCamp;

typedef struct GhCellInfo {
    int index;
    int q;
    int r;
    int s;
    GhCamp camp;
    float x; /* World X (East is +X) */
    float z; /* World Z (South is +Z, North is -Z) */
    int8_t neighbor[GH_DIR_COUNT]; /* -1 if off board */
} GhCellInfo;

/* Global immutable board topology (initialized once via gh_board_init) */
void gh_board_init(void);
const GhCellInfo *gh_board_cell(int index);
int gh_board_find_qr(int q, int r);
int gh_board_nearest_cell(float world_x, float world_z, float max_dist);

/* South camp (Player start, 10 cells) and North camp (AI start, 10 cells) */
const int *gh_board_south_camp(void);
const int *gh_board_north_camp(void);

/* Hex step distance between any two board cells */
int gh_board_hex_dist(int a, int b);

/* World bounds of the board star (for camera framing and board mesh) */
float gh_board_star_outer_radius(void);

#endif /* GH_BOARD_H */
