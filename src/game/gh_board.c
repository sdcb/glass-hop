#include "game/gh_board.h"

#include <stdlib.h>
#include <string.h>

static const int s_dir_dq[GH_DIR_COUNT] = { 1, -1, 0,  0,  1, -1 };
static const int s_dir_dr[GH_DIR_COUNT] = { 0,  0, 1, -1, -1,  1 };

static bool s_initialized = false;
static GhCellInfo s_cells[GH_BOARD_CELLS];
static int s_south_camp[GH_MARBLES_PER_SIDE];
static int s_north_camp[GH_MARBLES_PER_SIDE];

/* Lookup grid for q, r in [-8, +8] -> 17x17 */
#define GH_QR_OFFSET 8
#define GH_QR_SIZE 17
static int8_t s_qr_lookup[GH_QR_SIZE][GH_QR_SIZE];

static bool is_star_cell(int q, int r) {
    int s = -q - r;
    bool in_north_tri = (q <= 4 && r <= 4 && s <= 4);
    bool in_south_tri = (q >= -4 && r >= -4 && s >= -4);
    return in_north_tri || in_south_tri;
}

static GhCamp classify_camp(int q, int r, int s) {
    if (r >= 5) return GH_CAMP_SOUTH;
    if (r <= -5) return GH_CAMP_NORTH;
    if (q >= 5) return GH_CAMP_NE;
    if (q <= -5) return GH_CAMP_SW;
    if (s >= 5) return GH_CAMP_NW;
    if (s <= -5) return GH_CAMP_SE;
    return GH_CAMP_CENTER;
}

void gh_board_init(void) {
    if (s_initialized) return;

    memset(s_qr_lookup, -1, sizeof(s_qr_lookup));

    int count = 0;
    int south_n = 0;
    int north_n = 0;
    const float sqrt3_half = 0.8660254037844386f;

    /* Order deterministically row by row from North (r = -8) to South (r = +8) */
    for (int r = -8; r <= 8; ++r) {
        for (int q = -8; q <= 8; ++q) {
            if (!is_star_cell(q, r)) continue;
            int s = -q - r;
            GhCellInfo *c = &s_cells[count];
            c->index = count;
            c->q = q;
            c->r = r;
            c->s = s;
            c->camp = classify_camp(q, r, s);
            c->x = ((float)q + (float)r * 0.5f) * GH_CELL_SPACING;
            c->z = (float)r * sqrt3_half * GH_CELL_SPACING;
            for (int d = 0; d < GH_DIR_COUNT; ++d) c->neighbor[d] = -1;

            s_qr_lookup[q + GH_QR_OFFSET][r + GH_QR_OFFSET] = (int8_t)count;

            if (c->camp == GH_CAMP_SOUTH && south_n < GH_MARBLES_PER_SIDE) {
                s_south_camp[south_n++] = count;
            } else if (c->camp == GH_CAMP_NORTH && north_n < GH_MARBLES_PER_SIDE) {
                s_north_camp[north_n++] = count;
            }
            count++;
        }
    }

    /* Populate 6-way adjacency */
    for (int i = 0; i < count; ++i) {
        for (int d = 0; d < GH_DIR_COUNT; ++d) {
            int nq = s_cells[i].q + s_dir_dq[d];
            int nr = s_cells[i].r + s_dir_dr[d];
            s_cells[i].neighbor[d] = (int8_t)gh_board_find_qr(nq, nr);
        }
    }

    s_initialized = true;
}

const GhCellInfo *gh_board_cell(int index) {
    if (!s_initialized) gh_board_init();
    if (index < 0 || index >= GH_BOARD_CELLS) return NULL;
    return &s_cells[index];
}

int gh_board_find_qr(int q, int r) {
    if (q < -GH_QR_OFFSET || q > GH_QR_OFFSET || r < -GH_QR_OFFSET || r > GH_QR_OFFSET) {
        return -1;
    }
    return (int)s_qr_lookup[q + GH_QR_OFFSET][r + GH_QR_OFFSET];
}

int gh_board_nearest_cell(float world_x, float world_z, float max_dist) {
    if (!s_initialized) gh_board_init();
    int best = -1;
    float best_d2 = max_dist * max_dist;
    for (int i = 0; i < GH_BOARD_CELLS; ++i) {
        float dx = s_cells[i].x - world_x;
        float dz = s_cells[i].z - world_z;
        float d2 = dx * dx + dz * dz;
        if (d2 <= best_d2) {
            best_d2 = d2;
            best = i;
        }
    }
    return best;
}

const int *gh_board_south_camp(void) {
    if (!s_initialized) gh_board_init();
    return s_south_camp;
}

const int *gh_board_north_camp(void) {
    if (!s_initialized) gh_board_init();
    return s_north_camp;
}

int gh_board_hex_dist(int a, int b) {
    if (!s_initialized) gh_board_init();
    if (a < 0 || a >= GH_BOARD_CELLS || b < 0 || b >= GH_BOARD_CELLS) return 0;
    int dq = abs(s_cells[a].q - s_cells[b].q);
    int dr = abs(s_cells[a].r - s_cells[b].r);
    int ds = abs(s_cells[a].s - s_cells[b].s);
    int m = dq > dr ? dq : dr;
    return m > ds ? m : ds;
}

float gh_board_star_outer_radius(void) {
    /* Tip cells sit at radius 8 * sqrt(3)/2 = 6.928; add wood rim padding */
    return 7.75f * GH_CELL_SPACING;
}
