#include "game/gh_rules.h"
#include "game/gh_board.h"

#include <string.h>

void gh_rules_setup_initial(GhBoardState *state) {
    gh_board_init();
    memset(state, 0, sizeof(*state));
    const int *south = gh_board_south_camp();
    const int *north = gh_board_north_camp();
    for (int i = 0; i < GH_MARBLES_PER_SIDE; ++i) {
        state->cells[south[i]] = (uint8_t)GH_SIDE_PLAYER;
        state->cells[north[i]] = (uint8_t)GH_SIDE_AI;
    }
}

static inline bool cell_occupied(const GhBoardState *state, int cell, int start_cell) {
    if (cell == start_cell) return false;
    return state->cells[cell] != GH_SIDE_NONE;
}

static int find_jump_landing(const GhBoardState *state, int cur, int dir, int start_cell, bool long_jump) {
    if (!long_jump) {
        int mid = gh_board_cell(cur)->neighbor[dir];
        if (mid < 0 || !cell_occupied(state, mid, start_cell)) return -1;
        int land = gh_board_cell(mid)->neighbor[dir];
        if (land < 0 || cell_occupied(state, land, start_cell)) return -1;
        return land;
    }

    /* Symmetric long jump: step k cells to first occupied pivot, then k empty cells beyond it */
    int step = 0;
    int p = cur;
    int pivot = -1;
    while (true) {
        p = gh_board_cell(p)->neighbor[dir];
        if (p < 0) return -1;
        step++;
        if (cell_occupied(state, p, start_cell)) {
            pivot = p;
            break;
        }
    }

    p = pivot;
    for (int i = 0; i < step; ++i) {
        p = gh_board_cell(p)->neighbor[dir];
        if (p < 0 || cell_occupied(state, p, start_cell)) return -1;
    }
    return p;
}

int gh_rules_gen_moves_for_cell(
    const GhBoardState *state,
    int from_cell,
    bool long_jump,
    GhMove *out_moves,
    int max_out)
{
    gh_board_init();
    if (from_cell < 0 || from_cell >= GH_BOARD_CELLS || state->cells[from_cell] == GH_SIDE_NONE) {
        return 0;
    }

    int count = 0;
    const GhCellInfo *origin = gh_board_cell(from_cell);

    /* 1. Single-step adjacent moves */
    for (int d = 0; d < GH_DIR_COUNT; ++d) {
        int nb = origin->neighbor[d];
        if (nb >= 0 && state->cells[nb] == GH_SIDE_NONE) {
            if (count < max_out) {
                GhMove *m = &out_moves[count++];
                m->from = (int8_t)from_cell;
                m->to = (int8_t)nb;
                m->path_len = 2;
                m->is_jump = false;
                m->path[0] = (int8_t)from_cell;
                m->path[1] = (int8_t)nb;
            }
        }
    }

    /* 2. BFS over jump chains so each reachable destination gets a clean minimal-hop path */
    bool visited[GH_BOARD_CELLS];
    int8_t parent[GH_BOARD_CELLS];
    uint8_t depth[GH_BOARD_CELLS];
    int queue[GH_BOARD_CELLS];
    memset(visited, 0, sizeof(visited));
    memset(parent, -1, sizeof(parent));
    memset(depth, 0, sizeof(depth));

    int qhead = 0, qtail = 0;
    visited[from_cell] = true;
    queue[qtail++] = from_cell;

    while (qhead < qtail) {
        int cur = queue[qhead++];
        if (depth[cur] + 1 >= GH_MAX_PATH_LEN) continue;

        for (int d = 0; d < GH_DIR_COUNT; ++d) {
            int land = find_jump_landing(state, cur, d, from_cell, long_jump);
            if (land < 0 || visited[land]) continue;

            visited[land] = true;
            parent[land] = (int8_t)cur;
            depth[land] = (uint8_t)(depth[cur] + 1);
            queue[qtail++] = land;

            if (count < max_out) {
                GhMove *m = &out_moves[count++];
                m->from = (int8_t)from_cell;
                m->to = (int8_t)land;
                m->is_jump = true;
                uint8_t plen = (uint8_t)(depth[land] + 1);
                m->path_len = plen;
                int trace = land;
                for (int k = (int)plen - 1; k >= 0; --k) {
                    m->path[k] = (int8_t)trace;
                    trace = parent[trace];
                }
            }
        }
    }

    return count;
}

void gh_rules_gen_all_moves(
    const GhBoardState *state,
    GhSide side,
    bool long_jump,
    GhMoveList *out_list)
{
    gh_board_init();
    out_list->count = 0;
    for (int i = 0; i < GH_BOARD_CELLS; ++i) {
        if ((GhSide)state->cells[i] != side) continue;
        int remain = GH_MAX_PLAYER_MOVES - out_list->count;
        if (remain <= 0) break;
        int added = gh_rules_gen_moves_for_cell(
            state, i, long_jump, &out_list->moves[out_list->count], remain);
        out_list->count += added;
    }
}

void gh_rules_apply_move(GhBoardState *state, const GhMove *move) {
    uint8_t piece = state->cells[move->from];
    state->cells[move->from] = (uint8_t)GH_SIDE_NONE;
    state->cells[move->to] = piece;
}

int gh_rules_count_in_target(const GhBoardState *state, GhSide side) {
    gh_board_init();
    const int *target = (side == GH_SIDE_PLAYER) ? gh_board_north_camp() : gh_board_south_camp();
    int count = 0;
    for (int i = 0; i < GH_MARBLES_PER_SIDE; ++i) {
        if ((GhSide)state->cells[target[i]] == side) count++;
    }
    return count;
}

bool gh_rules_has_won(const GhBoardState *state, GhSide side) {
    return gh_rules_count_in_target(state, side) == GH_MARBLES_PER_SIDE;
}

GhSide gh_rules_check_winner(const GhBoardState *state) {
    if (gh_rules_has_won(state, GH_SIDE_PLAYER)) return GH_SIDE_PLAYER;
    if (gh_rules_has_won(state, GH_SIDE_AI)) return GH_SIDE_AI;
    return GH_SIDE_NONE;
}
