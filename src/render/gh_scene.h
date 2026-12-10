#ifndef GH_SCENE_H
#define GH_SCENE_H

#include "core/gh_math.h"
#include "core/gh_types.h"
#include "game/gh_session.h"
#include "render/gh_d3d11.h"

#include <stdbool.h>

typedef struct GhScene {
    /* Board + table pipeline */
    ID3D11VertexShader *board_vs;
    ID3D11PixelShader *board_ps;
    ID3D11InputLayout *board_il;
    ID3D11Buffer *board_vb;
    ID3D11Buffer *board_cb;
    UINT board_vert_count;

    /* Analytic glass marble pipeline */
    ID3D11VertexShader *marble_vs;
    ID3D11PixelShader *marble_ps;
    ID3D11InputLayout *marble_il;
    ID3D11Buffer *marble_vb;
    ID3D11Buffer *marble_cb;

    /* Glowing 3D hop arc / trail / sparkle pipeline */
    ID3D11VertexShader *effect_vs;
    ID3D11PixelShader *effect_ps;
    ID3D11InputLayout *effect_il;
    ID3D11Buffer *effect_vb;
    ID3D11Buffer *effect_cb;
    UINT effect_vb_cap;

    /* Shared D3D states */
    ID3D11RasterizerState *rs_cull_none;
    ID3D11DepthStencilState *ds_write;
    ID3D11DepthStencilState *ds_read_only;
    ID3D11BlendState *bs_opaque;
    ID3D11BlendState *bs_alpha;
    ID3D11BlendState *bs_additive;

    /* Camera state (smooth tilt blend between 3D tilted and pure top-down) */
    float time;
    float cam_topdown_blend; /* 0 = tilted 3D, 1 = pure top-down */
    GhVec3 cam_pos;
    GhVec3 cam_target;
    GhVec3 cam_right;
    GhVec3 cam_up;
    GhMat4 view_proj;
    GhMat4 inv_view_proj;

    /* Subtle hover light feedback */
    bool valid;
} GhScene;

bool gh_scene_init(GhScene *sc, GhD3D11 *d3d);
void gh_scene_destroy(GhScene *sc);

void gh_scene_update_camera(GhScene *sc, const GhSettings *settings, UINT vp_w, UINT vp_h, float dt, bool snap);
void gh_scene_render(GhScene *sc, GhD3D11 *d3d, const GhSession *session);

/* Screen pixel (px, py) -> board cell index (-1 if none) */
int gh_scene_pick_cell(const GhScene *sc, const GhSession *session, float px, float py, float vp_w, float vp_h);

/* Project world point to screen pixels (for optional HUD anchors) */
bool gh_scene_project(const GhScene *sc, GhVec3 world_pos, float vp_w, float vp_h, float *out_x, float *out_y);

#endif /* GH_SCENE_H */
