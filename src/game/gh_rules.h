#ifndef GH_RULES_H
#define GH_RULES_H

#include "core/gh_types.h"

typedef struct GhBoardState {
    uint8_t cells[GH_BOARD_CELLS]; /* GhSide values */
} GhBoardState;

typedef struct GhMove {
    int8_t from;
    int8_t to;
    uint8_t path_len;                 /* >= 2: path[0]=from ... path[path_len-1]=to */
    bool is_jump;                     /* true if >= 1 hop over marble(s) */
    int8_t path[GH_MAX_PATH_LEN];
} GhMove;

typedef struct GhMoveList {
    int count;
    GhMove moves[GH_MAX_PLAYER_MOVES];
} GhMoveList;

void gh_rules_setup_initial(GhBoardState *state);

/* Generate all legal moves for a single marble at `from_cell`. Returns count written (up to max_out). */
int gh_rules_gen_moves_for_cell(
    const GhBoardState *state,
    int from_cell,
    bool long_jump,
    GhMove *out_moves,
    int max_out);

/* Generate all legal moves for `side`. */
void gh_rules_gen_all_moves(
    const GhBoardState *state,
    GhSide side,
    bool long_jump,
    GhMoveList *out_list);

/* Apply move in-place (assumes legal). */
void gh_rules_apply_move(GhBoardState *state, const GhMove *move);

/* Count how many of `side`'s marbles are currently in their opponent's target camp (0..10). */
int gh_rules_count_in_target(const GhBoardState *state, GhSide side);

/* Check if `side` has won (all 10 marbles in target camp). */
bool gh_rules_has_won(const GhBoardState *state, GhSide side);

/* Returns winning side or GH_SIDE_NONE. */
GhSide gh_rules_check_winner(const GhBoardState *state);

#endif /* GH_RULES_H */
