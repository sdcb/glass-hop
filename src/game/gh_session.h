#ifndef GH_SESSION_H
#define GH_SESSION_H

#include "core/gh_math.h"
#include "core/gh_types.h"
#include "game/gh_rules.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct GhMarbleVisual {
    int id;
    GhSide side;
    int cell;
    GhVec3 pos;
    GhQuat orient;          /* 3D orientation of internal cat's-eye leaf */
    float lift;             /* Current vertical hover/select lift */
    float target_lift;
    float wobble_phase;     /* Post-landing subtle damped rock */
    float wobble_amp;
    GhVec3 wobble_axis;
} GhMarbleVisual;

typedef struct GhMoveAnim {
    bool active;
    int marble_idx;
    GhSide side;
    GhMove move;
    int seg_idx;            /* 0 .. path_len - 2 */
    float seg_t;            /* 0 .. 1 within current hop */
    float seg_duration;
    GhQuat seg_start_orient;
    GhQuat seg_end_orient;
} GhMoveAnim;

typedef struct GhUndoEntry {
    GhMove move;
    GhSide side;
    int marble_idx;
    GhQuat prev_orient;
    int prev_turn_count;
} GhUndoEntry;

typedef enum GhSessionEventKind {
    GH_EVT_NONE = 0,
    GH_EVT_SELECT = 1,
    GH_EVT_STEP_LAND = 2,
    GH_EVT_HOP_LAND = 3,
    GH_EVT_UNDO = 4,
    GH_EVT_HINT = 5,
    GH_EVT_WIN = 6,
    GH_EVT_LOSE = 7
} GhSessionEventKind;

typedef struct GhSessionEvent {
    GhSessionEventKind kind;
    int hop_index;  /* 0-based hop index within multi-hop chain */
    float world_x;  /* For stereo audio panning */
} GhSessionEvent;

#define GH_MAX_FRAME_EVENTS 16

typedef struct GhSession {
    GhSettings settings;
    GhStats stats;
    GhBoardState board;

    GhMarbleVisual marbles[GH_TOTAL_MARBLES];
    int8_t cell_to_marble[GH_BOARD_CELLS];

    GhSide turn;
    GhSide winner;
    int turn_count;
    bool game_recorded;

    int selected_cell;
    int hovered_cell;
    int hovered_move_idx;
    GhMove selected_moves[GH_MAX_CELL_MOVES];
    int selected_move_count;

    bool hint_active;
    GhMove hint_move;
    float hint_timer;

    bool last_move_valid;
    GhMove last_move;
    GhSide last_move_side;
    float last_move_age;

    GhMoveAnim anim;

    GhUndoEntry undo_stack[GH_MAX_UNDO_HISTORY];
    int undo_count;

    /* Async AI state (implemented via Win32 thread in gh_session.c) */
    bool ai_thinking;
    float ai_think_elapsed;
    float ai_min_delay;
    uint32_t ai_generation;
    bool ai_result_ready;
    GhMove ai_result_move;
    uint32_t rng_seed;

    /* Victory wave celebration timer */
    float victory_time;

    /* Per-frame events consumed by audio/particles */
    GhSessionEvent events[GH_MAX_FRAME_EVENTS];
    int event_count;

    void *ai_lock;
    void *ai_thread;
} GhSession;

void gh_session_init(GhSession *s, const GhSettings *settings, const GhStats *stats);
void gh_session_shutdown(GhSession *s);
void gh_session_new_game(GhSession *s);
void gh_session_apply_settings(GhSession *s, const GhSettings *new_settings);

/* User interactions */
bool gh_session_select_cell(GhSession *s, int cell);
void gh_session_clear_selection(GhSession *s);
void gh_session_set_hover_cell(GhSession *s, int cell);
bool gh_session_try_move_to(GhSession *s, int target_cell);
bool gh_session_can_undo(const GhSession *s);
bool gh_session_undo(GhSession *s);
bool gh_session_request_hint(GhSession *s);

/* Per-frame simulation tick */
void gh_session_update(GhSession *s, float dt);

/* Helper queries */
int gh_session_find_selected_move_to(const GhSession *s, int target_cell);
bool gh_session_is_player_interactive(const GhSession *s);

#endif /* GH_SESSION_H */
