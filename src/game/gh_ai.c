#include "game/gh_ai.h"
#include "game/gh_board.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define GH_AI_INF 10000000
#define GH_TT_BITS 15
#define GH_TT_SIZE (1 << GH_TT_BITS)
#define GH_TT_MASK (GH_TT_SIZE - 1)

typedef struct GhTtEntry {
    uint64_t key;
    int score;
    int8_t depth;
    uint8_t flag; /* 0=empty, 1=exact, 2=lower, 3=upper */
} GhTtEntry;

typedef struct GhScoredMove {
    GhMove move;
    int order_score;
} GhScoredMove;

static bool s_zobrist_ready = false;
static uint64_t s_zobrist_piece[GH_BOARD_CELLS][3];
static uint64_t s_zobrist_side;

static uint64_t splitmix64(uint64_t *state) {
    uint64_t z = (*state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static void init_zobrist(void) {
    if (s_zobrist_ready) return;
    uint64_t s = 0x51A55109C4EC4E25ULL;
    for (int i = 0; i < GH_BOARD_CELLS; ++i) {
        for (int p = 0; p < 3; ++p) {
            s_zobrist_piece[i][p] = splitmix64(&s);
        }
    }
    s_zobrist_side = splitmix64(&s);
    s_zobrist_ready = true;
}

static uint64_t compute_hash(const GhBoardState *state, GhSide side) {
    uint64_t h = (side == GH_SIDE_AI) ? s_zobrist_side : 0ULL;
    for (int i = 0; i < GH_BOARD_CELLS; ++i) {
        uint8_t p = state->cells[i];
        if (p != GH_SIDE_NONE) h ^= s_zobrist_piece[i][p];
    }
    return h;
}

/* Progress in [0..16] toward opponent tip for a cell */
static inline int cell_progress(int cell_idx, GhSide side) {
    const GhCellInfo *c = gh_board_cell(cell_idx);
    return (side == GH_SIDE_PLAYER) ? (8 - c->r) : (c->r + 8);
}

static int evaluate_side(const GhBoardState *state, GhSide side) {
    int score = 0;
    int in_target = 0;
    int min_prog = 16;
    int max_prog = 0;

    const GhCamp target_camp = (side == GH_SIDE_PLAYER) ? GH_CAMP_NORTH : GH_CAMP_SOUTH;
    const GhCamp home_camp = (side == GH_SIDE_PLAYER) ? GH_CAMP_SOUTH : GH_CAMP_NORTH;

    for (int i = 0; i < GH_BOARD_CELLS; ++i) {
        if ((GhSide)state->cells[i] != side) continue;
        const GhCellInfo *c = gh_board_cell(i);
        int prog = (side == GH_SIDE_PLAYER) ? (8 - c->r) : (c->r + 8);
        if (prog < min_prog) min_prog = prog;
        if (prog > max_prog) max_prog = prog;

        /* Primary forward progress */
        score += prog * 140;

        /* Penalize stragglers quadratically so pieces advance cohesively */
        int rem = 16 - prog;
        score -= rem * rem * 5;

        /* Favor central corridor for stronger jump ladders */
        float ax = fabsf(c->x);
        score -= (int)(ax * 22.0f);

        /* Reward filling target camp, especially deep tip slots first */
        if (c->camp == target_camp) {
            in_target++;
            score += 220 + (prog - 12) * 85;
        } else if (c->camp == home_camp) {
            /* Gentle nudge to vacate home camp cleanly */
            score -= 35;
        }
    }

    /* Cohesion: avoid overly stretched formations */
    int spread = max_prog - min_prog;
    if (spread > 6) {
        score -= (spread - 6) * 28;
    }

    if (in_target == GH_MARBLES_PER_SIDE) {
        score += 500000;
    }
    return score;
}

static int evaluate_board(const GhBoardState *state, GhSide side, int opp_weight_pct) {
    int my_score = evaluate_side(state, side);
    if (my_score >= 400000) return my_score;
    GhSide opp = gh_other_side(side);
    int opp_score = evaluate_side(state, opp);
    if (opp_score >= 400000) return -opp_score;
    return my_score - (opp_score * opp_weight_pct) / 100;
}

static int quick_move_order(const GhBoardState *state, const GhMove *m, GhSide side) {
    int p0 = cell_progress(m->from, side);
    int p1 = cell_progress(m->to, side);
    int delta = p1 - p0;
    const GhCellInfo *c0 = gh_board_cell(m->from);
    const GhCellInfo *c1 = gh_board_cell(m->to);

    int score = delta * 120;
    /* Bonus for pulling back-most marbles forward */
    if (delta > 0) score += (16 - p0) * 14;
    /* Bonus for moving toward center axis */
    score += (int)((fabsf(c0->x) - fabsf(c1->x)) * 24.0f);
    /* Bonus for multi-hop efficiency */
    if (m->is_jump) score += (int)(m->path_len - 1) * 18;
    /* Slight penalty for stepping backward out of target camp */
    GhCamp target = (side == GH_SIDE_PLAYER) ? GH_CAMP_NORTH : GH_CAMP_SOUTH;
    if (c0->camp == target && c1->camp != target) score -= 260;
    if (c1->camp == target && c0->camp != target) score += 160;
    (void)state;
    return score;
}

static int cmp_scored_move_desc(const void *a, const void *b) {
    const GhScoredMove *ma = (const GhScoredMove *)a;
    const GhScoredMove *mb = (const GhScoredMove *)b;
    return mb->order_score - ma->order_score;
}

typedef struct GhSearchCtx {
    GhTtEntry *tt;
    bool long_jump;
    int opp_weight_pct;
    int beam_width;
    int nodes;
    int max_nodes;
} GhSearchCtx;

static int alphabeta(
    GhSearchCtx *ctx,
    GhBoardState *state,
    uint64_t hash,
    GhSide side,
    int depth,
    int alpha,
    int beta)
{
    ctx->nodes++;

    if (gh_rules_has_won(state, side)) return 500000 + depth * 1000;
    if (gh_rules_has_won(state, gh_other_side(side))) return -500000 - depth * 1000;
    if (depth <= 0 || ctx->nodes >= ctx->max_nodes) {
        return evaluate_board(state, side, ctx->opp_weight_pct);
    }

    int orig_alpha = alpha;
    GhTtEntry *tte = &ctx->tt[hash & GH_TT_MASK];
    if (tte->flag != 0 && tte->key == hash && tte->depth >= depth) {
        if (tte->flag == 1) return tte->score;
        if (tte->flag == 2 && tte->score > alpha) alpha = tte->score;
        else if (tte->flag == 3 && tte->score < beta) beta = tte->score;
        if (alpha >= beta) return tte->score;
    }

    GhMoveList list;
    gh_rules_gen_all_moves(state, side, ctx->long_jump, &list);
    if (list.count == 0) {
        return evaluate_board(state, side, ctx->opp_weight_pct);
    }

    GhScoredMove scored[GH_MAX_PLAYER_MOVES];
    for (int i = 0; i < list.count; ++i) {
        scored[i].move = list.moves[i];
        scored[i].order_score = quick_move_order(state, &list.moves[i], side);
    }
    qsort(scored, (size_t)list.count, sizeof(GhScoredMove), cmp_scored_move_desc);

    int limit = list.count < ctx->beam_width ? list.count : ctx->beam_width;
    int best = -GH_AI_INF;
    GhSide opp = gh_other_side(side);

    for (int i = 0; i < limit; ++i) {
        const GhMove *m = &scored[i].move;
        uint8_t piece = state->cells[m->from];
        uint64_t next_hash = hash ^ s_zobrist_piece[m->from][piece] ^ s_zobrist_piece[m->to][piece] ^ s_zobrist_side;

        state->cells[m->from] = (uint8_t)GH_SIDE_NONE;
        state->cells[m->to] = piece;

        int val = -alphabeta(ctx, state, next_hash, opp, depth - 1, -beta, -alpha);

        state->cells[m->to] = (uint8_t)GH_SIDE_NONE;
        state->cells[m->from] = piece;

        if (val > best) best = val;
        if (val > alpha) alpha = val;
        if (alpha >= beta) break;
    }

    tte->key = hash;
    tte->score = best;
    tte->depth = (int8_t)depth;
    if (best <= orig_alpha) tte->flag = 3;
    else if (best >= beta) tte->flag = 2;
    else tte->flag = 1;

    return best;
}

static uint32_t xorshift32(uint32_t *s) {
    uint32_t x = *s ? *s : 0xA341316Cu;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

bool gh_ai_choose_move(
    const GhBoardState *state,
    GhSide side,
    GhDifficulty difficulty,
    bool long_jump,
    uint32_t rng_seed,
    GhMove *out_move)
{
    gh_board_init();
    init_zobrist();

    GhMoveList list;
    gh_rules_gen_all_moves(state, side, long_jump, &list);
    if (list.count == 0) return false;

    GhScoredMove scored[GH_MAX_PLAYER_MOVES];
    for (int i = 0; i < list.count; ++i) {
        scored[i].move = list.moves[i];
        scored[i].order_score = quick_move_order(state, &list.moves[i], side);
    }
    qsort(scored, (size_t)list.count, sizeof(GhScoredMove), cmp_scored_move_desc);

    /* Immediate winning move always taken on every difficulty */
    for (int i = 0; i < list.count; ++i) {
        GhBoardState tmp = *state;
        gh_rules_apply_move(&tmp, &scored[i].move);
        if (gh_rules_has_won(&tmp, side)) {
            *out_move = scored[i].move;
            return true;
        }
    }

    uint32_t rng = rng_seed ^ 0x9E3779B9u;

    /* EASY: friendly companion AI - focuses on own advancement with gentle human variety */
    if (difficulty == GH_DIFF_EASY) {
        int pool = list.count < 16 ? list.count : 16;
        int best_evals[16];
        int max_eval = -GH_AI_INF;

        for (int i = 0; i < pool; ++i) {
            GhBoardState tmp = *state;
            gh_rules_apply_move(&tmp, &scored[i].move);
            int ev = evaluate_side(&tmp, side);
            /* Gentle jitter so it plays warmly and occasionally leaves fun jump steps */
            int jitter = (int)(xorshift32(&rng) % 210u) - 105;
            best_evals[i] = ev + jitter;
            if (best_evals[i] > max_eval) max_eval = best_evals[i];
        }

        int pick = 0;
        int best_v = -GH_AI_INF;
        for (int i = 0; i < pool; ++i) {
            if (best_evals[i] > best_v) {
                best_v = best_evals[i];
                pick = i;
            }
        }
        *out_move = scored[pick].move;
        return true;
    }

    /* NORMAL & HARD: Alpha-Beta with transposition table */
    GhTtEntry *tt = (GhTtEntry *)calloc(GH_TT_SIZE, sizeof(GhTtEntry));
    if (!tt) {
        *out_move = scored[0].move;
        return true;
    }

    GhSearchCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.tt = tt;
    ctx.long_jump = long_jump;

    int depth = (difficulty == GH_DIFF_HARD) ? 3 : 2;
    int root_limit = (difficulty == GH_DIFF_HARD) ? 26 : 18;
    ctx.beam_width = (difficulty == GH_DIFF_HARD) ? 16 : 12;
    ctx.opp_weight_pct = (difficulty == GH_DIFF_HARD) ? 92 : 70;
    ctx.max_nodes = (difficulty == GH_DIFF_HARD) ? 18000 : 5000;

    if (root_limit > list.count) root_limit = list.count;

    GhBoardState work = *state;
    uint64_t root_hash = compute_hash(&work, side);
    GhSide opp = gh_other_side(side);

    int best_score = -GH_AI_INF;
    int best_idx = 0;

    for (int i = 0; i < root_limit; ++i) {
        const GhMove *m = &scored[i].move;
        uint8_t piece = work.cells[m->from];
        uint64_t next_hash = root_hash ^ s_zobrist_piece[m->from][piece] ^ s_zobrist_piece[m->to][piece] ^ s_zobrist_side;

        work.cells[m->from] = (uint8_t)GH_SIDE_NONE;
        work.cells[m->to] = piece;

        int val = -alphabeta(&ctx, &work, next_hash, opp, depth - 1, -GH_AI_INF, -best_score);

        work.cells[m->to] = (uint8_t)GH_SIDE_NONE;
        work.cells[m->from] = piece;

        /* Tiny tie-break variety on Normal so games stay fresh */
        if (difficulty == GH_DIFF_NORMAL) {
            val += (int)(xorshift32(&rng) % 19u) - 9;
        }

        if (val > best_score) {
            best_score = val;
            best_idx = i;
        }
    }

    *out_move = scored[best_idx].move;
    free(tt);
    return true;
}

bool gh_ai_find_hint(
    const GhBoardState *state,
    GhSide side,
    bool long_jump,
    GhMove *out_move)
{
    /* Use focused 2-ply tactical search without randomness for crisp, helpful player hints */
    gh_board_init();
    init_zobrist();

    GhMoveList list;
    gh_rules_gen_all_moves(state, side, long_jump, &list);
    if (list.count == 0) return false;

    GhScoredMove scored[GH_MAX_PLAYER_MOVES];
    for (int i = 0; i < list.count; ++i) {
        scored[i].move = list.moves[i];
        scored[i].order_score = quick_move_order(state, &list.moves[i], side);
    }
    qsort(scored, (size_t)list.count, sizeof(GhScoredMove), cmp_scored_move_desc);

    for (int i = 0; i < list.count; ++i) {
        GhBoardState tmp = *state;
        gh_rules_apply_move(&tmp, &scored[i].move);
        if (gh_rules_has_won(&tmp, side)) {
            *out_move = scored[i].move;
            return true;
        }
    }

    int pool = list.count < 24 ? list.count : 24;
    int best_val = -GH_AI_INF;
    int best_idx = 0;
    for (int i = 0; i < pool; ++i) {
        GhBoardState tmp = *state;
        gh_rules_apply_move(&tmp, &scored[i].move);
        int ev = evaluate_side(&tmp, side);
        /* Give a slight bonus to exciting multi-hop leaps for player delight */
        if (scored[i].move.is_jump && scored[i].move.path_len >= 3) {
            ev += (int)(scored[i].move.path_len - 2) * 28;
        }
        if (ev > best_val) {
            best_val = ev;
            best_idx = i;
        }
    }
    *out_move = scored[best_idx].move;
    return true;
}
