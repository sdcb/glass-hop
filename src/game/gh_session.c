#include "game/gh_session.h"
#include "game/gh_ai.h"
#include "game/gh_board.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

typedef struct GhAiJob {
    GhSession *session;
    GhBoardState board;
    GhDifficulty difficulty;
    bool long_jump;
    uint32_t generation;
    uint32_t rng_seed;
} GhAiJob;

static void push_event(GhSession *s, GhSessionEventKind kind, int hop_index, float world_x) {
    if (s->event_count >= GH_MAX_FRAME_EVENTS) return;
    GhSessionEvent *e = &s->events[s->event_count++];
    e->kind = kind;
    e->hop_index = hop_index;
    e->world_x = world_x;
}

static void lock_ai(GhSession *s) {
#ifdef _WIN32
    if (s->ai_lock) EnterCriticalSection((CRITICAL_SECTION *)s->ai_lock);
#else
    (void)s;
#endif
}

static void unlock_ai(GhSession *s) {
#ifdef _WIN32
    if (s->ai_lock) LeaveCriticalSection((CRITICAL_SECTION *)s->ai_lock);
#else
    (void)s;
#endif
}

static void cancel_ai_job(GhSession *s) {
    lock_ai(s);
    s->ai_generation++;
    s->ai_thinking = false;
    s->ai_result_ready = false;
    unlock_ai(s);
}

#ifdef _WIN32
static DWORD WINAPI ai_worker_proc(LPVOID param) {
    GhAiJob *job = (GhAiJob *)param;
    GhMove chosen;
    memset(&chosen, 0, sizeof(chosen));
    bool ok = gh_ai_choose_move(
        &job->board,
        GH_SIDE_AI,
        job->difficulty,
        job->long_jump,
        job->rng_seed,
        &chosen);

    GhSession *s = job->session;
    lock_ai(s);
    if (ok && s->ai_generation == job->generation) {
        s->ai_result_move = chosen;
        s->ai_result_ready = true;
    } else if (!ok && s->ai_generation == job->generation) {
        s->ai_thinking = false;
    }
    unlock_ai(s);

    free(job);
    return 0;
}
#endif

static void start_ai_turn(GhSession *s) {
    if (s->winner != GH_SIDE_NONE || s->turn != GH_SIDE_AI) return;

    lock_ai(s);
    s->ai_generation++;
    uint32_t gen = s->ai_generation;
    s->ai_thinking = true;
    s->ai_think_elapsed = 0.0f;
    s->ai_result_ready = false;
    s->ai_min_delay = (s->settings.difficulty == GH_DIFF_EASY) ? 0.36f : 0.42f;
    s->rng_seed = s->rng_seed * 1664525u + 1013904223u;
    uint32_t seed = s->rng_seed;
    unlock_ai(s);

#ifdef _WIN32
    if (s->ai_thread) {
        CloseHandle((HANDLE)s->ai_thread);
        s->ai_thread = NULL;
    }
    GhAiJob *job = (GhAiJob *)malloc(sizeof(GhAiJob));
    if (job) {
        job->session = s;
        job->board = s->board;
        job->difficulty = s->settings.difficulty;
        job->long_jump = s->settings.long_jump;
        job->generation = gen;
        job->rng_seed = seed;
        HANDLE h = CreateThread(NULL, 0, ai_worker_proc, job, 0, NULL);
        if (h) {
            s->ai_thread = (void *)h;
            return;
        }
        free(job);
    }
#endif

    /* Fallback synchronous execution if thread creation fails */
    GhMove chosen;
    if (gh_ai_choose_move(&s->board, GH_SIDE_AI, s->settings.difficulty, s->settings.long_jump, seed, &chosen)) {
        lock_ai(s);
        if (s->ai_generation == gen) {
            s->ai_result_move = chosen;
            s->ai_result_ready = true;
        }
        unlock_ai(s);
    }
}

static GhQuat initial_leaf_orientation(void) {
    /* Neatly aligned cat's-eye leaf orientation at game start, angled gently toward viewer */
    GhQuat q1 = gh_quat_from_axis_angle(gh_v3(0.0f, 1.0f, 0.0f), 0.38f);
    GhQuat q2 = gh_quat_from_axis_angle(gh_v3(1.0f, 0.0f, 0.0f), 0.24f);
    return gh_quat_norm(gh_quat_mul(q1, q2));
}

static void setup_segment_anim(GhSession *s, int seg_idx) {
    GhMoveAnim *a = &s->anim;
    a->seg_idx = seg_idx;
    a->seg_t = 0.0f;

    const GhCellInfo *c0 = gh_board_cell(a->move.path[seg_idx]);
    const GhCellInfo *c1 = gh_board_cell(a->move.path[seg_idx + 1]);
    GhVec3 disp = gh_v3(c1->x - c0->x, 0.0f, c1->z - c0->z);
    float dist = gh_v3_len(disp);

    if (a->move.is_jump) {
        /* Snappy yet graceful parabolic hop; scales gently for long symmetric leaps */
        a->seg_duration = gh_clampf(0.20f + dist * 0.032f, 0.22f, 0.36f);
    } else {
        a->seg_duration = 0.19f;
    }

    GhMarbleVisual *mv = &s->marbles[a->marble_idx];
    a->seg_start_orient = mv->orient;
    /* Roll naturally in 3D along travel direction; hops spin slightly more freely in air */
    float roll_factor = a->move.is_jump ? 1.18f : 1.0f;
    GhQuat roll = gh_quat_roll_delta(gh_v3_scale(disp, roll_factor), GH_MARBLE_RADIUS);
    a->seg_end_orient = gh_quat_norm(gh_quat_mul(roll, a->seg_start_orient));
}

static void begin_move_execution(GhSession *s, const GhMove *move, GhSide side) {
    int midx = s->cell_to_marble[move->from];
    if (midx < 0) return;

    /* Push onto undo history before modifying board */
    if (s->undo_count < GH_MAX_UNDO_HISTORY) {
        GhUndoEntry *u = &s->undo_stack[s->undo_count++];
        u->move = *move;
        u->side = side;
        u->marble_idx = midx;
        u->prev_orient = s->marbles[midx].orient;
        u->prev_turn_count = s->turn_count;
    }

    /* Update logical board immediately so state stays coherent */
    gh_rules_apply_move(&s->board, move);
    s->cell_to_marble[move->from] = -1;
    s->cell_to_marble[move->to] = (int8_t)midx;
    s->marbles[midx].cell = move->to;
    s->marbles[midx].target_lift = 0.0f;

    if (side == GH_SIDE_PLAYER) {
        s->turn_count++;
        int hops = move->is_jump ? (int)(move->path_len - 1) : 0;
        if (hops > s->stats.longest_chain_hops) {
            s->stats.longest_chain_hops = hops;
        }
    }

    /* Clear selection & hint */
    s->selected_cell = -1;
    s->selected_move_count = 0;
    s->hovered_move_idx = -1;
    s->hint_active = false;

    /* Record last move for visual trail */
    s->last_move_valid = true;
    s->last_move = *move;
    s->last_move_side = side;
    s->last_move_age = 0.0f;

    /* Start hop animation */
    s->anim.active = true;
    s->anim.marble_idx = midx;
    s->anim.side = side;
    s->anim.move = *move;
    setup_segment_anim(s, 0);
}

static void finish_move_animation(GhSession *s) {
    GhMoveAnim *a = &s->anim;
    GhMarbleVisual *mv = &s->marbles[a->marble_idx];
    const GhCellInfo *dst = gh_board_cell(a->move.to);
    mv->pos = gh_v3(dst->x, GH_BOARD_TOP_Y + GH_MARBLE_RADIUS, dst->z);
    mv->orient = a->seg_end_orient;
    mv->lift = 0.0f;
    mv->target_lift = 0.0f;

    /* Trigger subtle post-landing damped wobble */
    const GhCellInfo *prev = gh_board_cell(a->move.path[a->move.path_len - 2]);
    GhVec3 dir = gh_v3_norm(gh_v3(dst->x - prev->x, 0.0f, dst->z - prev->z));
    mv->wobble_axis = gh_v3_cross(gh_v3(0.0f, 1.0f, 0.0f), dir);
    mv->wobble_phase = 0.0f;
    mv->wobble_amp = a->move.is_jump ? 0.16f : 0.08f;

    GhSide moved_side = a->side;
    a->active = false;

    /* Check winner */
    GhSide w = gh_rules_check_winner(&s->board);
    if (w != GH_SIDE_NONE) {
        s->winner = w;
        s->victory_time = 0.0f;
        if (!s->game_recorded) {
            s->game_recorded = true;
            s->stats.games_played++;
            if (w == GH_SIDE_PLAYER) {
                s->stats.games_won++;
                if (s->stats.best_win_turns == 0 || s->turn_count < s->stats.best_win_turns) {
                    s->stats.best_win_turns = s->turn_count;
                }
            }
        }
        push_event(s, w == GH_SIDE_PLAYER ? GH_EVT_WIN : GH_EVT_LOSE, 0, 0.0f);
        return;
    }

    /* Switch turns */
    s->turn = gh_other_side(moved_side);
    if (s->turn == GH_SIDE_AI) {
        start_ai_turn(s);
    }
}

void gh_session_init(GhSession *s, const GhSettings *settings, const GhStats *stats) {
    gh_board_init();
    memset(s, 0, sizeof(*s));
    s->settings = settings ? *settings : gh_settings_default();
    if (stats) s->stats = *stats;
    s->rng_seed = 0x13579BDFu;
#ifdef _WIN32
    s->rng_seed ^= (uint32_t)GetTickCount();
    CRITICAL_SECTION *cs = (CRITICAL_SECTION *)malloc(sizeof(CRITICAL_SECTION));
    if (cs) {
        InitializeCriticalSection(cs);
        s->ai_lock = cs;
    }
#endif
    gh_session_new_game(s);
}

void gh_session_shutdown(GhSession *s) {
    cancel_ai_job(s);
#ifdef _WIN32
    if (s->ai_thread) {
        WaitForSingleObject((HANDLE)s->ai_thread, 2000);
        CloseHandle((HANDLE)s->ai_thread);
        s->ai_thread = NULL;
    }
    if (s->ai_lock) {
        DeleteCriticalSection((CRITICAL_SECTION *)s->ai_lock);
        free(s->ai_lock);
        s->ai_lock = NULL;
    }
#endif
}

void gh_session_new_game(GhSession *s) {
    cancel_ai_job(s);
    gh_rules_setup_initial(&s->board);
    memset(s->cell_to_marble, -1, sizeof(s->cell_to_marble));

    GhQuat init_q = initial_leaf_orientation();
    const int *south = gh_board_south_camp();
    const int *north = gh_board_north_camp();

    int idx = 0;
    for (int i = 0; i < GH_MARBLES_PER_SIDE; ++i) {
        const GhCellInfo *c = gh_board_cell(south[i]);
        GhMarbleVisual *mv = &s->marbles[idx];
        memset(mv, 0, sizeof(*mv));
        mv->id = idx;
        mv->side = GH_SIDE_PLAYER;
        mv->cell = south[i];
        mv->pos = gh_v3(c->x, GH_BOARD_TOP_Y + GH_MARBLE_RADIUS, c->z);
        mv->orient = init_q;
        s->cell_to_marble[south[i]] = (int8_t)idx;
        idx++;
    }
    for (int i = 0; i < GH_MARBLES_PER_SIDE; ++i) {
        const GhCellInfo *c = gh_board_cell(north[i]);
        GhMarbleVisual *mv = &s->marbles[idx];
        memset(mv, 0, sizeof(*mv));
        mv->id = idx;
        mv->side = GH_SIDE_AI;
        mv->cell = north[i];
        mv->pos = gh_v3(c->x, GH_BOARD_TOP_Y + GH_MARBLE_RADIUS, c->z);
        mv->orient = init_q;
        s->cell_to_marble[north[i]] = (int8_t)idx;
        idx++;
    }

    s->turn = s->settings.ai_first ? GH_SIDE_AI : GH_SIDE_PLAYER;
    s->winner = GH_SIDE_NONE;
    s->turn_count = 0;
    s->game_recorded = false;
    s->selected_cell = -1;
    s->hovered_cell = -1;
    s->hovered_move_idx = -1;
    s->selected_move_count = 0;
    s->hint_active = false;
    s->last_move_valid = false;
    s->anim.active = false;
    s->undo_count = 0;
    s->victory_time = 0.0f;
    s->event_count = 0;

    if (s->turn == GH_SIDE_AI) {
        start_ai_turn(s);
    }
}

void gh_session_apply_settings(GhSession *s, const GhSettings *new_settings) {
    bool rule_changed = (s->settings.long_jump != new_settings->long_jump);
    s->settings = *new_settings;
    if (rule_changed && s->selected_cell >= 0) {
        s->selected_move_count = gh_rules_gen_moves_for_cell(
            &s->board, s->selected_cell, s->settings.long_jump,
            s->selected_moves, GH_MAX_CELL_MOVES);
        s->hovered_move_idx = gh_session_find_selected_move_to(s, s->hovered_cell);
    }
}

bool gh_session_is_player_interactive(const GhSession *s) {
    return s->winner == GH_SIDE_NONE && s->turn == GH_SIDE_PLAYER && !s->anim.active;
}

int gh_session_find_selected_move_to(const GhSession *s, int target_cell) {
    if (s->selected_cell < 0 || target_cell < 0) return -1;
    for (int i = 0; i < s->selected_move_count; ++i) {
        if (s->selected_moves[i].to == target_cell) return i;
    }
    return -1;
}

bool gh_session_select_cell(GhSession *s, int cell) {
    if (!gh_session_is_player_interactive(s)) return false;
    if (cell < 0 || cell >= GH_BOARD_CELLS) return false;
    if ((GhSide)s->board.cells[cell] != GH_SIDE_PLAYER) return false;

    if (s->selected_cell >= 0 && s->cell_to_marble[s->selected_cell] >= 0) {
        s->marbles[s->cell_to_marble[s->selected_cell]].target_lift = 0.0f;
    }

    s->selected_cell = cell;
    s->selected_move_count = gh_rules_gen_moves_for_cell(
        &s->board, cell, s->settings.long_jump,
        s->selected_moves, GH_MAX_CELL_MOVES);
    s->hovered_move_idx = gh_session_find_selected_move_to(s, s->hovered_cell);

    int midx = s->cell_to_marble[cell];
    if (midx >= 0) {
        s->marbles[midx].target_lift = 0.28f;
        push_event(s, GH_EVT_SELECT, 0, gh_board_cell(cell)->x);
    }
    return true;
}

void gh_session_clear_selection(GhSession *s) {
    if (s->selected_cell >= 0 && s->cell_to_marble[s->selected_cell] >= 0) {
        s->marbles[s->cell_to_marble[s->selected_cell]].target_lift = 0.0f;
    }
    s->selected_cell = -1;
    s->selected_move_count = 0;
    s->hovered_move_idx = -1;
}

void gh_session_set_hover_cell(GhSession *s, int cell) {
    s->hovered_cell = cell;
    s->hovered_move_idx = gh_session_find_selected_move_to(s, cell);
}

bool gh_session_try_move_to(GhSession *s, int target_cell) {
    if (!gh_session_is_player_interactive(s)) return false;
    int idx = gh_session_find_selected_move_to(s, target_cell);
    if (idx < 0) return false;

    GhMove chosen = s->selected_moves[idx];
    begin_move_execution(s, &chosen, GH_SIDE_PLAYER);
    return true;
}

bool gh_session_can_undo(const GhSession *s) {
    if (s->undo_count <= 0) return false;
    /* Ensure at least one player move exists on the stack */
    for (int i = s->undo_count - 1; i >= 0; --i) {
        if (s->undo_stack[i].side == GH_SIDE_PLAYER) return true;
    }
    return false;
}

static void revert_one_undo(GhSession *s) {
    GhUndoEntry u = s->undo_stack[--s->undo_count];
    s->board.cells[u.move.to] = (uint8_t)GH_SIDE_NONE;
    s->board.cells[u.move.from] = (uint8_t)u.side;
    s->cell_to_marble[u.move.to] = -1;
    s->cell_to_marble[u.move.from] = (int8_t)u.marble_idx;

    GhMarbleVisual *mv = &s->marbles[u.marble_idx];
    const GhCellInfo *orig = gh_board_cell(u.move.from);
    mv->cell = u.move.from;
    mv->pos = gh_v3(orig->x, GH_BOARD_TOP_Y + GH_MARBLE_RADIUS, orig->z);
    mv->orient = u.prev_orient;
    mv->lift = 0.0f;
    mv->target_lift = 0.0f;
    mv->wobble_amp = 0.0f;

    s->turn_count = u.prev_turn_count;
}

bool gh_session_undo(GhSession *s) {
    if (!gh_session_can_undo(s)) return false;

    cancel_ai_job(s);
    s->anim.active = false;
    gh_session_clear_selection(s);
    s->winner = GH_SIDE_NONE;
    s->hint_active = false;
    s->last_move_valid = false;

    /* Pop until we have undone one full player move (and any AI response after it) */
    while (s->undo_count > 0) {
        GhSide top_side = s->undo_stack[s->undo_count - 1].side;
        revert_one_undo(s);
        if (top_side == GH_SIDE_PLAYER) break;
    }

    s->turn = GH_SIDE_PLAYER;
    push_event(s, GH_EVT_UNDO, 0, 0.0f);
    return true;
}

bool gh_session_request_hint(GhSession *s) {
    if (!gh_session_is_player_interactive(s)) return false;
    GhMove hint;
    if (!gh_ai_find_hint(&s->board, GH_SIDE_PLAYER, s->settings.long_jump, &hint)) {
        return false;
    }
    s->hint_active = true;
    s->hint_move = hint;
    s->hint_timer = 0.0f;
    gh_session_select_cell(s, hint.from);
    push_event(s, GH_EVT_HINT, 0, gh_board_cell(hint.from)->x);
    return true;
}

void gh_session_update(GhSession *s, float dt) {
    dt = gh_clampf(dt, 0.0f, 0.05f);
    s->event_count = 0;

    if (s->hint_active) {
        s->hint_timer += dt;
        if (s->hint_timer > 6.5f) s->hint_active = false;
    }

    if (s->last_move_valid) {
        s->last_move_age += dt;
    }

    if (s->winner != GH_SIDE_NONE) {
        s->victory_time += dt;
    }

    /* Smooth marble lift and post-landing wobble decay */
    float lift_alpha = 1.0f - expf(-16.0f * dt);
    for (int i = 0; i < GH_TOTAL_MARBLES; ++i) {
        GhMarbleVisual *mv = &s->marbles[i];
        mv->lift = gh_lerpf(mv->lift, mv->target_lift, lift_alpha);
        if (mv->wobble_amp > 0.001f) {
            mv->wobble_phase += dt * 18.0f;
            mv->wobble_amp *= expf(-7.5f * dt);
        } else {
            mv->wobble_amp = 0.0f;
        }

        if (!s->anim.active || s->anim.marble_idx != i) {
            const GhCellInfo *c = gh_board_cell(mv->cell);
            float celeb = 0.0f;
            if (s->winner != GH_SIDE_NONE && mv->side == s->winner) {
                float phase = s->victory_time * 4.2f - (float)(i % GH_MARBLES_PER_SIDE) * 0.45f;
                if (phase > 0.0f) {
                    float wave = sinf(phase);
                    if (wave > 0.0f) celeb = wave * wave * 0.34f;
                }
            }
            mv->pos = gh_v3(c->x, GH_BOARD_TOP_Y + GH_MARBLE_RADIUS + mv->lift + celeb, c->z);
        }
    }

    /* Advance move animation */
    if (s->anim.active) {
        GhMoveAnim *a = &s->anim;
        a->seg_t += dt / a->seg_duration;
        if (a->seg_t >= 1.0f) {
            int landed_cell = a->move.path[a->seg_idx + 1];
            float wx = gh_board_cell(landed_cell)->x;
            push_event(
                s,
                a->move.is_jump ? GH_EVT_HOP_LAND : GH_EVT_STEP_LAND,
                a->seg_idx,
                wx);

            GhMarbleVisual *mv = &s->marbles[a->marble_idx];
            mv->orient = a->seg_end_orient;

            if (a->seg_idx + 1 < (int)a->move.path_len - 1) {
                setup_segment_anim(s, a->seg_idx + 1);
            } else {
                finish_move_animation(s);
                return;
            }
        }

        const GhCellInfo *c0 = gh_board_cell(a->move.path[a->seg_idx]);
        const GhCellInfo *c1 = gh_board_cell(a->move.path[a->seg_idx + 1]);
        float t = gh_clampf(a->seg_t, 0.0f, 1.0f);
        float te = gh_ease_in_out_cubic(t);

        float x = gh_lerpf(c0->x, c1->x, te);
        float z = gh_lerpf(c0->z, c1->z, te);
        float seg_dist = hypotf(c1->x - c0->x, c1->z - c0->z);

        float arc_h = a->move.is_jump ? gh_clampf(0.55f + seg_dist * 0.24f, 0.78f, 1.85f) : 0.10f;
        float y = GH_BOARD_TOP_Y + GH_MARBLE_RADIUS + 4.0f * arc_h * t * (1.0f - t);

        GhMarbleVisual *mv = &s->marbles[a->marble_idx];
        mv->pos = gh_v3(x, y, z);
        mv->orient = gh_quat_slerp(a->seg_start_orient, a->seg_end_orient, te);
    }

    /* Check async AI result once minimum natural thinking beat has elapsed */
    if (!s->anim.active && s->turn == GH_SIDE_AI && s->winner == GH_SIDE_NONE) {
        bool ready = false;
        GhMove ai_move;
        lock_ai(s);
        if (s->ai_thinking) {
            s->ai_think_elapsed += dt;
            if (s->ai_result_ready && s->ai_think_elapsed >= s->ai_min_delay) {
                ready = true;
                ai_move = s->ai_result_move;
                s->ai_thinking = false;
                s->ai_result_ready = false;
            }
        }
        unlock_ai(s);

        if (ready) {
            begin_move_execution(s, &ai_move, GH_SIDE_AI);
        }
    }
}
