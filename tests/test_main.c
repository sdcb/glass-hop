#include "audio/gh_synth.h"
#include "core/gh_math.h"
#include "core/gh_storage.h"
#include "game/gh_ai.h"
#include "game/gh_board.h"
#include "game/gh_rules.h"
#include "game/gh_session.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures = 0;

#define EXPECT_TRUE(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

#define EXPECT_EQ(a, b) do { \
    int _a = (int)(a), _b = (int)(b); \
    if (_a != _b) { \
        fprintf(stderr, "FAIL [%s:%d]: %s (%d) != %s (%d)\n", __FILE__, __LINE__, #a, _a, #b, _b); \
        g_failures++; \
    } \
} while (0)

static void test_board_geometry(void) {
    gh_board_init();

    int south_cnt = 0, north_cnt = 0, center_cnt = 0;
    for (int i = 0; i < GH_BOARD_CELLS; ++i) {
        const GhCellInfo *c = gh_board_cell(i);
        EXPECT_TRUE(c != NULL);
        EXPECT_EQ(c->q + c->r + c->s, 0);
        EXPECT_EQ(gh_board_find_qr(c->q, c->r), i);

        if (c->camp == GH_CAMP_SOUTH) south_cnt++;
        else if (c->camp == GH_CAMP_NORTH) north_cnt++;
        else if (c->camp == GH_CAMP_CENTER) center_cnt++;

        /* Symmetry: every neighbor points back */
        static const int opp[6] = { 1, 0, 3, 2, 5, 4 };
        for (int d = 0; d < GH_DIR_COUNT; ++d) {
            int nb = c->neighbor[d];
            if (nb >= 0) {
                EXPECT_EQ(gh_board_cell(nb)->neighbor[opp[d]], i);
            }
        }
    }
    EXPECT_EQ(south_cnt, 10);
    EXPECT_EQ(north_cnt, 10);
    EXPECT_EQ(center_cnt, 61);

    /* Tip coordinates */
    int north_tip = gh_board_find_qr(4, -8);
    int south_tip = gh_board_find_qr(-4, 8);
    EXPECT_TRUE(north_tip >= 0 && south_tip >= 0);
    EXPECT_EQ(gh_board_hex_dist(north_tip, south_tip), 16);
}

static void test_standard_and_long_jumps(void) {
    gh_board_init();
    GhBoardState st;
    gh_rules_setup_initial(&st);

    EXPECT_EQ(gh_rules_count_in_target(&st, GH_SIDE_PLAYER), 0);
    EXPECT_EQ(gh_rules_count_in_target(&st, GH_SIDE_AI), 0);
    EXPECT_EQ(gh_rules_check_winner(&st), GH_SIDE_NONE);

    /* Initial position: player should have legal single steps and hops out of south camp */
    GhMoveList all;
    gh_rules_gen_all_moves(&st, GH_SIDE_PLAYER, false, &all);
    EXPECT_EQ(all.count, 14); /* Classic Chinese Checkers opening: 14 legal moves (8 steps + 6 jumps) */

    /* Multi-hop chain test on clean board */
    memset(&st, 0, sizeof(st));
    int start = gh_board_find_qr(0, 4);
    int p1    = gh_board_find_qr(0, 3);
    int p2    = gh_board_find_qr(0, 1);
    int mid   = gh_board_find_qr(0, 2);
    int end   = gh_board_find_qr(0, 0);
    st.cells[start] = GH_SIDE_PLAYER;
    st.cells[p1] = GH_SIDE_AI;
    st.cells[p2] = GH_SIDE_PLAYER;

    GhMove moves[GH_MAX_CELL_MOVES];
    int n = gh_rules_gen_moves_for_cell(&st, start, false, moves, GH_MAX_CELL_MOVES);
    bool found_double_hop = false;
    for (int i = 0; i < n; ++i) {
        if (moves[i].to == end && moves[i].is_jump && moves[i].path_len == 3) {
            EXPECT_EQ(moves[i].path[0], start);
            EXPECT_EQ(moves[i].path[1], mid);
            EXPECT_EQ(moves[i].path[2], end);
            found_double_hop = true;
        }
    }
    EXPECT_TRUE(found_double_hop);

    /* Symmetric long jump test: jump over a pivot 2 steps away, landing 2 steps past it */
    memset(&st, 0, sizeof(st));
    int ls = gh_board_find_qr(0, 4);
    int lp = gh_board_find_qr(0, 2); /* 2 steps away */
    int le = gh_board_find_qr(0, 0); /* 2 steps beyond pivot */
    st.cells[ls] = GH_SIDE_PLAYER;
    st.cells[lp] = GH_SIDE_AI;

    int n_std = gh_rules_gen_moves_for_cell(&st, ls, false, moves, GH_MAX_CELL_MOVES);
    bool std_reaches_le = false;
    for (int i = 0; i < n_std; ++i) if (moves[i].to == le) std_reaches_le = true;
    EXPECT_TRUE(!std_reaches_le);

    int n_long = gh_rules_gen_moves_for_cell(&st, ls, true, moves, GH_MAX_CELL_MOVES);
    bool long_reaches_le = false;
    for (int i = 0; i < n_long; ++i) if (moves[i].to == le && moves[i].is_jump) long_reaches_le = true;
    EXPECT_TRUE(long_reaches_le);
}

static void test_ai_and_win_detection(void) {
    gh_board_init();
    GhBoardState st;
    gh_rules_setup_initial(&st);

    for (int diff = GH_DIFF_EASY; diff <= GH_DIFF_HARD; ++diff) {
        GhMove m;
        bool ok = gh_ai_choose_move(&st, GH_SIDE_AI, (GhDifficulty)diff, false, 12345u + (uint32_t)diff, &m);
        EXPECT_TRUE(ok);
        EXPECT_EQ(st.cells[m.from], GH_SIDE_AI);
        EXPECT_EQ(st.cells[m.to], GH_SIDE_NONE);
        EXPECT_TRUE(m.path_len >= 2);
    }

    /* One move away from winning: AI must immediately take the winning move */
    memset(&st, 0, sizeof(st));
    const int *south = gh_board_south_camp();
    int missing = south[0]; /* Front row of South camp, adjacent to center */
    for (int i = 1; i < GH_MARBLES_PER_SIDE; ++i) {
        st.cells[south[i]] = GH_SIDE_AI;
    }
    /* Place last AI marble adjacent to missing target slot */
    int adj = -1;
    for (int d = 0; d < GH_DIR_COUNT; ++d) {
        int nb = gh_board_cell(missing)->neighbor[d];
        if (nb >= 0 && st.cells[nb] == GH_SIDE_NONE) {
            adj = nb;
            break;
        }
    }
    EXPECT_TRUE(adj >= 0);
    st.cells[adj] = GH_SIDE_AI;
    st.cells[gh_board_find_qr(0, 0)] = GH_SIDE_PLAYER;

    GhMove win_m;
    EXPECT_TRUE(gh_ai_choose_move(&st, GH_SIDE_AI, GH_DIFF_EASY, false, 7u, &win_m));
    EXPECT_EQ(win_m.to, missing);
    gh_rules_apply_move(&st, &win_m);
    EXPECT_EQ(gh_rules_check_winner(&st), GH_SIDE_AI);
}

static void test_session_and_undo_and_orient(void) {
    GhSettings cfg = gh_settings_default();
    GhStats st;
    memset(&st, 0, sizeof(st));

    GhSession s;
    gh_session_init(&s, &cfg, &st);

    /* Initial cat's-eye orientations should all match cleanly */
    GhQuat q0 = s.marbles[0].orient;
    for (int i = 1; i < GH_TOTAL_MARBLES; ++i) {
        EXPECT_TRUE(fabsf(s.marbles[i].orient.w - q0.w) < 1e-5f);
    }

    /* Pick a front-row player marble and execute a move */
    int front = gh_board_find_qr(-1, 5);
    EXPECT_TRUE(gh_session_select_cell(&s, front));
    EXPECT_TRUE(s.selected_move_count > 0);
    int dst = s.selected_moves[0].to;
    int moved_id = s.cell_to_marble[front];

    EXPECT_TRUE(gh_session_try_move_to(&s, dst));
    for (int step = 0; step < 30; ++step) gh_session_update(&s, 0.02f);

    /* After moving, that marble's 3D cat's-eye orientation must have rolled away from initial */
    GhQuat q_after = s.marbles[moved_id].orient;
    float dot = fabsf(q_after.x * q0.x + q_after.y * q0.y + q_after.z * q0.z + q_after.w * q0.w);
    EXPECT_TRUE(dot < 0.99f);

    /* Undo should restore both cell and exact original 3D orientation */
    EXPECT_TRUE(gh_session_can_undo(&s));
    EXPECT_TRUE(gh_session_undo(&s));
    EXPECT_EQ(s.board.cells[front], GH_SIDE_PLAYER);
    EXPECT_EQ(s.board.cells[dst], GH_SIDE_NONE);
    EXPECT_TRUE(fabsf(s.marbles[moved_id].orient.w - q0.w) < 1e-5f);

    gh_session_shutdown(&s);
}

static void test_storage_and_synth(void) {
    GhSettings w_cfg = gh_settings_default();
    w_cfg.difficulty = GH_DIFF_HARD;
    w_cfg.long_jump = true;
    w_cfg.wood_theme = GH_WOOD_MAPLE;
    w_cfg.player_color = GH_COLOR_EMERALD;
    w_cfg.bgm_volume = 0.42f;

    GhStats w_st = { 12, 9, 27, 5 };
    const char *tmp = "test_glass_hop_settings.json";
    EXPECT_TRUE(gh_storage_save(tmp, &w_cfg, &w_st));

    GhSettings r_cfg;
    GhStats r_st;
    EXPECT_TRUE(gh_storage_load(tmp, &r_cfg, &r_st));
    EXPECT_EQ(r_cfg.difficulty, GH_DIFF_HARD);
    EXPECT_TRUE(r_cfg.long_jump);
    EXPECT_EQ(r_cfg.wood_theme, GH_WOOD_MAPLE);
    EXPECT_EQ(r_cfg.player_color, GH_COLOR_EMERALD);
    EXPECT_EQ(r_st.games_played, 12);
    EXPECT_EQ(r_st.games_won, 9);
    EXPECT_EQ(r_st.best_win_turns, 27);
    EXPECT_EQ(r_st.longest_chain_hops, 5);
    remove(tmp);

    GhSfxBank bank;
    gh_synth_init_bank(&bank);
    for (int i = 0; i < GH_SFX_COUNT; ++i) {
        EXPECT_TRUE(bank.clips[i].samples != NULL);
        EXPECT_TRUE(bank.clips[i].frame_count > 1000);
    }
    gh_synth_free_bank(&bank);

    GhBgmSynth bgm;
    gh_bgm_init(&bgm, 42u);
    float buf[1024];
    memset(buf, 0, sizeof(buf));
    gh_bgm_render_stereo(&bgm, buf, 512, 48000, 0.5f);
    float energy = 0.0f;
    for (int i = 0; i < 1024; ++i) energy += fabsf(buf[i]);
    EXPECT_TRUE(energy > 0.01f);
}

int main(void) {
    test_board_geometry();
    test_standard_and_long_jumps();
    test_ai_and_win_detection();
    test_session_and_undo_and_orient();
    test_storage_and_synth();

    if (g_failures == 0) {
        printf("All GlassHop unit tests PASSED.\n");
        return 0;
    }
    printf("GlassHop unit tests FAILED (%d failures).\n", g_failures);
    return 1;
}
