#ifndef GH_AI_H
#define GH_AI_H

#include "core/gh_types.h"
#include "game/gh_rules.h"

/* Compute a move for `side` at the requested difficulty. Returns true if a legal move exists. */
bool gh_ai_choose_move(
    const GhBoardState *state,
    GhSide side,
    GhDifficulty difficulty,
    bool long_jump,
    uint32_t rng_seed,
    GhMove *out_move);

/* Compute a helpful recommended move for the player (for the "Hint" button). */
bool gh_ai_find_hint(
    const GhBoardState *state,
    GhSide side,
    bool long_jump,
    GhMove *out_move);

#endif /* GH_AI_H */
