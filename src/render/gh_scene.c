#define COBJMACROS
#define CINTERFACE

#include "render/gh_scene.h"
#include "render/gh_shaders.h"
#include "game/gh_board.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Declare D3DCompile directly so we avoid MinGW CINTERFACE conflicts in d3d11shader.h */
#ifndef D3DCOMPILE_OPTIMIZATION_LEVEL3
#define D3DCOMPILE_OPTIMIZATION_LEVEL3 (1u << 15)
#endif
HRESULT WINAPI D3DCompile(
    LPCVOID pSrcData,
    SIZE_T SrcDataSize,
    LPCSTR pSourceName,
    const D3D_SHADER_MACRO *pDefines,
    void *pInclude,
    LPCSTR pEntrypoint,
    LPCSTR pTarget,
    UINT Flags1,
    UINT Flags2,
    ID3DBlob **ppCode,
    ID3DBlob **ppErrorMsgs);

typedef struct GhBoardVert {
    float px, py, pz;
    float nx, ny, nz;
    float kind;
} GhBoardVert;

typedef struct GhMarbleVert {
    float qx, qy;
} GhMarbleVert;

typedef struct GhEffectVert {
    float px, py, pz;
    float r, g, b, a;
    float u, v;
} GhEffectVert;

typedef struct GhBoardCB {
    GhMat4 view_proj;
    GhVec4 cam_pos;
    GhVec4 light_dir;
    GhVec4 player_col;
    GhVec4 ai_col;
    GhVec4 hint_cells;
    GhVec4 marble_pos[20];
    GhVec4 marble_col[20];
    GhVec4 valid_pos[32];
} GhBoardCB;

typedef struct GhMarbleCB {
    GhMat4 view_proj;
    GhVec4 cam_pos;
    GhVec4 cam_right;
    GhVec4 cam_up;
    GhVec4 light_dir;
    GhVec4 sphere_pos;
    GhVec4 color_core;
    GhVec4 color_edge;
    GhVec4 quat;
} GhMarbleCB;

typedef struct GhEffectCB {
    GhMat4 view_proj;
    GhVec4 params;
} GhEffectCB;

typedef struct GhMarblePalette {
    GhVec3 core;
    GhVec3 edge;
    GhVec3 caustic;
} GhMarblePalette;

static GhMarblePalette get_marble_palette(GhMarbleColor c) {
    switch (c) {
        case GH_COLOR_RUBY:
            return (GhMarblePalette){
                { 0.92f, 0.10f, 0.14f },
                { 1.00f, 0.36f, 0.28f },
                { 1.00f, 0.28f, 0.22f }
            };
        case GH_COLOR_SAPPHIRE:
            return (GhMarblePalette){
                { 0.08f, 0.34f, 0.96f },
                { 0.22f, 0.72f, 1.00f },
                { 0.22f, 0.62f, 1.00f }
            };
        case GH_COLOR_EMERALD:
            return (GhMarblePalette){
                { 0.06f, 0.72f, 0.32f },
                { 0.30f, 0.96f, 0.58f },
                { 0.22f, 0.94f, 0.48f }
            };
        case GH_COLOR_AMBER:
            return (GhMarblePalette){
                { 0.96f, 0.56f, 0.04f },
                { 1.00f, 0.84f, 0.28f },
                { 1.00f, 0.76f, 0.20f }
            };
        case GH_COLOR_AMETHYST:
            return (GhMarblePalette){
                { 0.58f, 0.16f, 0.92f },
                { 0.84f, 0.48f, 1.00f },
                { 0.78f, 0.38f, 1.00f }
            };
        default:
            return get_marble_palette(GH_COLOR_RUBY);
    }
}

static bool compile_shader(
    const char *src,
    const char *entry,
    const char *profile,
    ID3DBlob **out_blob)
{
    ID3DBlob *err = NULL;
    HRESULT hr = D3DCompile(
        src, strlen(src), NULL, NULL, NULL,
        entry, profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
        out_blob, &err);
    if (FAILED(hr)) {
        if (err) {
            OutputDebugStringA((const char *)ID3D10Blob_GetBufferPointer(err));
            ID3D10Blob_Release(err);
        }
        return false;
    }
    if (err) ID3D10Blob_Release(err);
    return true;
}

static void push_tri(
    GhBoardVert *verts,
    UINT *count,
    GhVec3 a, GhVec3 b, GhVec3 c,
    GhVec3 n,
    float kind)
{
    verts[(*count)++] = (GhBoardVert){ a.x, a.y, a.z, n.x, n.y, n.z, kind };
    verts[(*count)++] = (GhBoardVert){ b.x, b.y, b.z, n.x, n.y, n.z, kind };
    verts[(*count)++] = (GhBoardVert){ c.x, c.y, c.z, n.x, n.y, n.z, kind };
}

static bool create_board_mesh(GhScene *sc, ID3D11Device *dev) {
    /* 12 star contour vertices (alternating outer tip & inner valley) with lush wooden margin */
    const float r_top_outer = 8.28f;
    const float r_top_inner = r_top_outer / 1.7320508f;
    const float r_rim_outer = 8.56f;
    const float r_rim_inner = r_rim_outer / 1.7320508f;
    const float y_top = 0.0f;
    const float y_bevel = -0.15f;
    const float y_bot = -0.44f;

    GhVec2 top_ring[12];
    GhVec2 rim_ring[12];
    for (int i = 0; i < 12; ++i) {
        float ang = -GH_PI * 0.5f + (float)i * (GH_PI / 6.0f);
        float rt = (i % 2 == 0) ? r_top_outer : r_top_inner;
        float rr = (i % 2 == 0) ? r_rim_outer : r_rim_inner;
        top_ring[i] = (GhVec2){ cosf(ang) * rt, sinf(ang) * rt };
        rim_ring[i] = (GhVec2){ cosf(ang) * rr, sinf(ang) * rr };
    }

    /* 2 table tris + 12 top tris + 24 bevel tris + 24 side tris = 62 tris = 186 verts */
    GhBoardVert verts[256];
    UINT vc = 0;

    /* Tabletop plane */
    const float ts = 38.0f;
    GhVec3 t0 = { -ts, y_bot, -ts };
    GhVec3 t1 = {  ts, y_bot, -ts };
    GhVec3 t2 = {  ts, y_bot,  ts };
    GhVec3 t3 = { -ts, y_bot,  ts };
    push_tri(verts, &vc, t0, t1, t2, gh_v3(0.0f, 1.0f, 0.0f), 0.0f);
    push_tri(verts, &vc, t0, t2, t3, gh_v3(0.0f, 1.0f, 0.0f), 0.0f);

    /* Star board top face */
    GhVec3 center = gh_v3(0.0f, y_top, 0.0f);
    for (int i = 0; i < 12; ++i) {
        int j = (i + 1) % 12;
        GhVec3 a = gh_v3(top_ring[i].x, y_top, top_ring[i].y);
        GhVec3 b = gh_v3(top_ring[j].x, y_top, top_ring[j].y);
        push_tri(verts, &vc, center, a, b, gh_v3(0.0f, 1.0f, 0.0f), 1.0f);

        /* Chamfer bevel quad */
        GhVec3 c = gh_v3(rim_ring[j].x, y_bevel, rim_ring[j].y);
        GhVec3 d = gh_v3(rim_ring[i].x, y_bevel, rim_ring[i].y);
        GhVec3 bn = gh_v3_norm(gh_v3_cross(gh_v3_sub(d, a), gh_v3_sub(b, a)));
        if (bn.y < 0.0f) bn = gh_v3_scale(bn, -1.0f);
        push_tri(verts, &vc, a, d, c, bn, 2.0f);
        push_tri(verts, &vc, a, c, b, bn, 2.0f);

        /* Vertical carved side skirt */
        GhVec3 e = gh_v3(rim_ring[i].x, y_bot, rim_ring[i].y);
        GhVec3 f = gh_v3(rim_ring[j].x, y_bot, rim_ring[j].y);
        GhVec3 sn = gh_v3_norm(gh_v3(bn.x, 0.0f, bn.z));
        push_tri(verts, &vc, d, e, f, sn, 2.0f);
        push_tri(verts, &vc, d, f, c, sn, 2.0f);
    }

    sc->board_vert_count = vc;

    D3D11_BUFFER_DESC bd;
    memset(&bd, 0, sizeof(bd));
    bd.ByteWidth = vc * sizeof(GhBoardVert);
    bd.Usage = D3D11_USAGE_IMMUTABLE;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;

    D3D11_SUBRESOURCE_DATA sd;
    memset(&sd, 0, sizeof(sd));
    sd.pSysMem = verts;

    return SUCCEEDED(ID3D11Device_CreateBuffer(dev, &bd, &sd, &sc->board_vb));
}

bool gh_scene_init(GhScene *sc, GhD3D11 *d3d) {
    memset(sc, 0, sizeof(*sc));
    ID3D11Device *dev = d3d->device;
    if (!dev) return false;

    ID3DBlob *vsb = NULL, *psb = NULL;

    /* 1. Board & Table shader */
    if (!compile_shader(GH_HLSL_BOARD, "vs_main", "vs_4_0", &vsb) ||
        !compile_shader(GH_HLSL_BOARD, "ps_main", "ps_4_0", &psb)) {
        goto fail;
    }
    if (FAILED(ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(vsb), ID3D10Blob_GetBufferSize(vsb), NULL, &sc->board_vs)) ||
        FAILED(ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(psb), ID3D10Blob_GetBufferSize(psb), NULL, &sc->board_ps))) {
        goto fail;
    }
    D3D11_INPUT_ELEMENT_DESC board_elems[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32_FLOAT,       0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };
    if (FAILED(ID3D11Device_CreateInputLayout(dev, board_elems, 3, ID3D10Blob_GetBufferPointer(vsb), ID3D10Blob_GetBufferSize(vsb), &sc->board_il))) {
        goto fail;
    }
    ID3D10Blob_Release(vsb); vsb = NULL;
    ID3D10Blob_Release(psb); psb = NULL;

    /* 2. Analytic Cat's-Eye Glass Marble shader */
    if (!compile_shader(GH_HLSL_MARBLE, "vs_main", "vs_4_0", &vsb) ||
        !compile_shader(GH_HLSL_MARBLE, "ps_main", "ps_4_0", &psb)) {
        goto fail;
    }
    if (FAILED(ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(vsb), ID3D10Blob_GetBufferSize(vsb), NULL, &sc->marble_vs)) ||
        FAILED(ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(psb), ID3D10Blob_GetBufferSize(psb), NULL, &sc->marble_ps))) {
        goto fail;
    }
    D3D11_INPUT_ELEMENT_DESC marble_elems[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };
    if (FAILED(ID3D11Device_CreateInputLayout(dev, marble_elems, 1, ID3D10Blob_GetBufferPointer(vsb), ID3D10Blob_GetBufferSize(vsb), &sc->marble_il))) {
        goto fail;
    }
    ID3D10Blob_Release(vsb); vsb = NULL;
    ID3D10Blob_Release(psb); psb = NULL;

    /* 3. Luminous 3D Arc & Sparkle shader */
    if (!compile_shader(GH_HLSL_EFFECT, "vs_main", "vs_4_0", &vsb) ||
        !compile_shader(GH_HLSL_EFFECT, "ps_main", "ps_4_0", &psb)) {
        goto fail;
    }
    if (FAILED(ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(vsb), ID3D10Blob_GetBufferSize(vsb), NULL, &sc->effect_vs)) ||
        FAILED(ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(psb), ID3D10Blob_GetBufferSize(psb), NULL, &sc->effect_ps))) {
        goto fail;
    }
    D3D11_INPUT_ELEMENT_DESC eff_elems[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 28, D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };
    if (FAILED(ID3D11Device_CreateInputLayout(dev, eff_elems, 3, ID3D10Blob_GetBufferPointer(vsb), ID3D10Blob_GetBufferSize(vsb), &sc->effect_il))) {
        goto fail;
    }
    ID3D10Blob_Release(vsb); vsb = NULL;
    ID3D10Blob_Release(psb); psb = NULL;

    /* Geometry buffers */
    if (!create_board_mesh(sc, dev)) goto fail;

    GhMarbleVert quad[6] = {
        { -1.0f, -1.0f }, { -1.0f,  1.0f }, {  1.0f,  1.0f },
        { -1.0f, -1.0f }, {  1.0f,  1.0f }, {  1.0f, -1.0f }
    };
    D3D11_BUFFER_DESC qbd;
    memset(&qbd, 0, sizeof(qbd));
    qbd.ByteWidth = sizeof(quad);
    qbd.Usage = D3D11_USAGE_IMMUTABLE;
    qbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA qsd = { quad, 0, 0 };
    if (FAILED(ID3D11Device_CreateBuffer(dev, &qbd, &qsd, &sc->marble_vb))) goto fail;

    sc->effect_vb_cap = 8192;
    D3D11_BUFFER_DESC ebd;
    memset(&ebd, 0, sizeof(ebd));
    ebd.ByteWidth = sc->effect_vb_cap * sizeof(GhEffectVert);
    ebd.Usage = D3D11_USAGE_DYNAMIC;
    ebd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    ebd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(ID3D11Device_CreateBuffer(dev, &ebd, NULL, &sc->effect_vb))) goto fail;

    /* Constant buffers */
    D3D11_BUFFER_DESC cbd;
    memset(&cbd, 0, sizeof(cbd));
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    cbd.ByteWidth = (sizeof(GhBoardCB) + 15) & ~15u;
    if (FAILED(ID3D11Device_CreateBuffer(dev, &cbd, NULL, &sc->board_cb))) goto fail;
    cbd.ByteWidth = (sizeof(GhMarbleCB) + 15) & ~15u;
    if (FAILED(ID3D11Device_CreateBuffer(dev, &cbd, NULL, &sc->marble_cb))) goto fail;
    cbd.ByteWidth = (sizeof(GhEffectCB) + 15) & ~15u;
    if (FAILED(ID3D11Device_CreateBuffer(dev, &cbd, NULL, &sc->effect_cb))) goto fail;

    /* Rasterizer, DepthStencil & Blend states */
    D3D11_RASTERIZER_DESC rsd;
    memset(&rsd, 0, sizeof(rsd));
    rsd.FillMode = D3D11_FILL_SOLID;
    rsd.CullMode = D3D11_CULL_NONE;
    rsd.MultisampleEnable = TRUE;
    rsd.AntialiasedLineEnable = TRUE;
    if (FAILED(ID3D11Device_CreateRasterizerState(dev, &rsd, &sc->rs_cull_none))) goto fail;

    D3D11_DEPTH_STENCIL_DESC dsd;
    memset(&dsd, 0, sizeof(dsd));
    dsd.DepthEnable = TRUE;
    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    dsd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    if (FAILED(ID3D11Device_CreateDepthStencilState(dev, &dsd, &sc->ds_write))) goto fail;
    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    if (FAILED(ID3D11Device_CreateDepthStencilState(dev, &dsd, &sc->ds_read_only))) goto fail;

    D3D11_BLEND_DESC bsd;
    memset(&bsd, 0, sizeof(bsd));
    bsd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(ID3D11Device_CreateBlendState(dev, &bsd, &sc->bs_opaque))) goto fail;

    bsd.RenderTarget[0].BlendEnable = TRUE;
    bsd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bsd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bsd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bsd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bsd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bsd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    if (FAILED(ID3D11Device_CreateBlendState(dev, &bsd, &sc->bs_alpha))) goto fail;

    bsd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bsd.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    if (FAILED(ID3D11Device_CreateBlendState(dev, &bsd, &sc->bs_additive))) goto fail;

    sc->valid = true;
    return true;

fail:
    if (vsb) ID3D10Blob_Release(vsb);
    if (psb) ID3D10Blob_Release(psb);
    gh_scene_destroy(sc);
    return false;
}

void gh_scene_destroy(GhScene *sc) {
    if (sc->bs_additive)  { ID3D11BlendState_Release(sc->bs_additive); sc->bs_additive = NULL; }
    if (sc->bs_alpha)     { ID3D11BlendState_Release(sc->bs_alpha); sc->bs_alpha = NULL; }
    if (sc->bs_opaque)    { ID3D11BlendState_Release(sc->bs_opaque); sc->bs_opaque = NULL; }
    if (sc->ds_read_only) { ID3D11DepthStencilState_Release(sc->ds_read_only); sc->ds_read_only = NULL; }
    if (sc->ds_write)     { ID3D11DepthStencilState_Release(sc->ds_write); sc->ds_write = NULL; }
    if (sc->rs_cull_none) { ID3D11RasterizerState_Release(sc->rs_cull_none); sc->rs_cull_none = NULL; }
    if (sc->effect_cb)    { ID3D11Buffer_Release(sc->effect_cb); sc->effect_cb = NULL; }
    if (sc->marble_cb)    { ID3D11Buffer_Release(sc->marble_cb); sc->marble_cb = NULL; }
    if (sc->board_cb)     { ID3D11Buffer_Release(sc->board_cb); sc->board_cb = NULL; }
    if (sc->effect_vb)    { ID3D11Buffer_Release(sc->effect_vb); sc->effect_vb = NULL; }
    if (sc->marble_vb)    { ID3D11Buffer_Release(sc->marble_vb); sc->marble_vb = NULL; }
    if (sc->board_vb)     { ID3D11Buffer_Release(sc->board_vb); sc->board_vb = NULL; }
    if (sc->effect_il)    { ID3D11InputLayout_Release(sc->effect_il); sc->effect_il = NULL; }
    if (sc->effect_ps)    { ID3D11PixelShader_Release(sc->effect_ps); sc->effect_ps = NULL; }
    if (sc->effect_vs)    { ID3D11VertexShader_Release(sc->effect_vs); sc->effect_vs = NULL; }
    if (sc->marble_il)    { ID3D11InputLayout_Release(sc->marble_il); sc->marble_il = NULL; }
    if (sc->marble_ps)    { ID3D11PixelShader_Release(sc->marble_ps); sc->marble_ps = NULL; }
    if (sc->marble_vs)    { ID3D11VertexShader_Release(sc->marble_vs); sc->marble_vs = NULL; }
    if (sc->board_il)     { ID3D11InputLayout_Release(sc->board_il); sc->board_il = NULL; }
    if (sc->board_ps)     { ID3D11PixelShader_Release(sc->board_ps); sc->board_ps = NULL; }
    if (sc->board_vs)     { ID3D11VertexShader_Release(sc->board_vs); sc->board_vs = NULL; }
    sc->valid = false;
}

void gh_scene_update_camera(GhScene *sc, const GhSettings *settings, UINT vp_w, UINT vp_h, float dt, bool snap) {
    sc->time += dt;
    float target_blend = (settings->camera_mode == GH_CAM_TOP_DOWN) ? 1.0f : 0.0f;
    if (snap) {
        sc->cam_topdown_blend = target_blend;
    } else {
        float k = 1.0f - expf(-9.5f * gh_clampf(dt, 0.0f, 0.05f));
        sc->cam_topdown_blend = gh_lerpf(sc->cam_topdown_blend, target_blend, k);
    }

    float aspect = (vp_h > 0) ? ((float)vp_w / (float)vp_h) : 1.6f;
    float fov_y = 38.0f * (GH_PI / 180.0f);

    /* Ensure the full 6-pointed star (diameter ~17.1) fits comfortably with HUD margins */
    float need_v = 10.85f / tanf(fov_y * 0.5f);
    float fov_x = 2.0f * atanf(tanf(fov_y * 0.5f) * aspect);
    float need_h = 9.95f / tanf(fov_x * 0.5f);
    float dist = need_v > need_h ? need_v : need_h;
    dist = gh_clampf(dist, 26.0f, 46.0f);

    /* Tilt angle: ~21 deg in 3D mode, ~0.8 deg in top-down mode (avoids lookAt gimbal lock) */
    float tilt_deg = gh_lerpf(21.5f, 0.6f, sc->cam_topdown_blend);
    float tilt = tilt_deg * (GH_PI / 180.0f);

    sc->cam_target = gh_v3(0.0f, -0.10f, gh_lerpf(0.35f, 0.0f, sc->cam_topdown_blend));
    sc->cam_pos = gh_v3(
        sc->cam_target.x,
        sc->cam_target.y + dist * cosf(tilt),
        sc->cam_target.z + dist * sinf(tilt));

    GhVec3 up_hint = gh_v3(0.0f, 0.0f, -1.0f);
    GhMat4 view = gh_mat4_look_at_rh(sc->cam_pos, sc->cam_target, up_hint);
    GhMat4 proj = gh_mat4_perspective_rh(fov_y, aspect, 1.0f, 120.0f);
    sc->view_proj = gh_mat4_mul(proj, view);
    gh_mat4_invert(sc->view_proj, &sc->inv_view_proj);

    GhVec3 fwd = gh_v3_norm(gh_v3_sub(sc->cam_target, sc->cam_pos));
    sc->cam_right = gh_v3_norm(gh_v3_cross(fwd, up_hint));
    sc->cam_up = gh_v3_norm(gh_v3_cross(sc->cam_right, fwd));
}

static void append_ribbon_arc(
    GhEffectVert *verts,
    UINT *vc,
    UINT cap,
    GhVec3 p0,
    GhVec3 p1,
    float arc_height,
    float half_width,
    GhVec4 color,
    GhVec3 cam_pos,
    float u_offset)
{
    const int segs = 18;
    for (int s = 0; s < segs; ++s) {
        if (*vc + 6 > cap) return;
        float t0 = (float)s / (float)segs;
        float t1 = (float)(s + 1) / (float)segs;

        GhVec3 a = gh_v3_lerp(p0, p1, t0);
        a.y += 4.0f * arc_height * t0 * (1.0f - t0);
        GhVec3 b = gh_v3_lerp(p0, p1, t1);
        b.y += 4.0f * arc_height * t1 * (1.0f - t1);

        GhVec3 tang = gh_v3_norm(gh_v3_sub(b, a));
        GhVec3 to_cam = gh_v3_norm(gh_v3_sub(cam_pos, gh_v3_scale(gh_v3_add(a, b), 0.5f)));
        GhVec3 side = gh_v3_norm(gh_v3_cross(tang, to_cam));

        /* Taper ends slightly for graceful look */
        float w0 = half_width * (0.65f + 0.35f * sinf(t0 * GH_PI));
        float w1 = half_width * (0.65f + 0.35f * sinf(t1 * GH_PI));

        GhVec3 aL = gh_v3_add(a, gh_v3_scale(side, -w0));
        GhVec3 aR = gh_v3_add(a, gh_v3_scale(side,  w0));
        GhVec3 bL = gh_v3_add(b, gh_v3_scale(side, -w1));
        GhVec3 bR = gh_v3_add(b, gh_v3_scale(side,  w1));

        float u0 = u_offset + t0;
        float u1 = u_offset + t1;

        verts[(*vc)++] = (GhEffectVert){ aL.x, aL.y, aL.z, color.x, color.y, color.z, color.w, u0, -1.0f };
        verts[(*vc)++] = (GhEffectVert){ aR.x, aR.y, aR.z, color.x, color.y, color.z, color.w, u0,  1.0f };
        verts[(*vc)++] = (GhEffectVert){ bR.x, bR.y, bR.z, color.x, color.y, color.z, color.w, u1,  1.0f };

        verts[(*vc)++] = (GhEffectVert){ aL.x, aL.y, aL.z, color.x, color.y, color.z, color.w, u0, -1.0f };
        verts[(*vc)++] = (GhEffectVert){ bR.x, bR.y, bR.z, color.x, color.y, color.z, color.w, u1,  1.0f };
        verts[(*vc)++] = (GhEffectVert){ bL.x, bL.y, bL.z, color.x, color.y, color.z, color.w, u1, -1.0f };
    }
}

static void append_move_arcs(
    GhEffectVert *verts,
    UINT *vc,
    UINT cap,
    const GhMove *move,
    GhVec4 color,
    float width,
    GhVec3 cam_pos)
{
    for (int k = 0; k < (int)move->path_len - 1; ++k) {
        const GhCellInfo *c0 = gh_board_cell(move->path[k]);
        const GhCellInfo *c1 = gh_board_cell(move->path[k + 1]);
        GhVec3 p0 = gh_v3(c0->x, GH_BOARD_TOP_Y + 0.16f, c0->z);
        GhVec3 p1 = gh_v3(c1->x, GH_BOARD_TOP_Y + 0.16f, c1->z);
        float d = hypotf(c1->x - c0->x, c1->z - c0->z);
        float h = move->is_jump ? gh_clampf(0.58f + d * 0.25f, 0.78f, 1.85f) : 0.28f;
        append_ribbon_arc(verts, vc, cap, p0, p1, h, width, color, cam_pos, (float)k * 1.15f);
    }
}

static void append_sparkle(
    GhEffectVert *verts,
    UINT *vc,
    UINT cap,
    GhVec3 center,
    float size,
    GhVec4 color,
    GhVec3 right,
    GhVec3 up)
{
    if (*vc + 6 > cap) return;
    GhVec3 bl = gh_v3_sub(gh_v3_sub(center, gh_v3_scale(right, size)), gh_v3_scale(up, size));
    GhVec3 br = gh_v3_sub(gh_v3_add(center, gh_v3_scale(right, size)), gh_v3_scale(up, size));
    GhVec3 tr = gh_v3_add(gh_v3_add(center, gh_v3_scale(right, size)), gh_v3_scale(up, size));
    GhVec3 tl = gh_v3_add(gh_v3_sub(center, gh_v3_scale(right, size)), gh_v3_scale(up, size));

    verts[(*vc)++] = (GhEffectVert){ bl.x, bl.y, bl.z, color.x, color.y, color.z, color.w, -3.0f, -1.0f };
    verts[(*vc)++] = (GhEffectVert){ br.x, br.y, br.z, color.x, color.y, color.z, color.w, -1.0f, -1.0f };
    verts[(*vc)++] = (GhEffectVert){ tr.x, tr.y, tr.z, color.x, color.y, color.z, color.w, -1.0f,  1.0f };
    verts[(*vc)++] = (GhEffectVert){ bl.x, bl.y, bl.z, color.x, color.y, color.z, color.w, -3.0f, -1.0f };
    verts[(*vc)++] = (GhEffectVert){ tr.x, tr.y, tr.z, color.x, color.y, color.z, color.w, -1.0f,  1.0f };
    verts[(*vc)++] = (GhEffectVert){ tl.x, tl.y, tl.z, color.x, color.y, color.z, color.w, -3.0f,  1.0f };
}

void gh_scene_render(GhScene *sc, GhD3D11 *d3d, const GhSession *session) {
    if (!sc->valid || !d3d->ctx) return;
    ID3D11DeviceContext *ctx = d3d->ctx;

    GhMarbleColor p_col_id = session->settings.player_color;
    GhMarbleColor a_col_id = gh_ai_color_for_player(p_col_id);
    GhMarblePalette p_pal = get_marble_palette(p_col_id);
    GhMarblePalette a_pal = get_marble_palette(a_col_id);

    /* Warm sunlight from upper-left front-top casting rich caustics toward lower-right */
    GhVec3 light_dir = gh_v3_norm(gh_v3(-0.42f, 0.84f, -0.34f));

    ID3D11DeviceContext_RSSetState(ctx, sc->rs_cull_none);
    float blend_f[4] = { 0, 0, 0, 0 };

    /* ---- Pass 1: Tabletop + 3D Chamfered Hardwood Board + Caustics ---- */
    D3D11_MAPPED_SUBRESOURCE map;
    if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)sc->board_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
        GhBoardCB *cb = (GhBoardCB *)map.pData;
        memset(cb, 0, sizeof(*cb));
        cb->view_proj = sc->view_proj;
        cb->cam_pos = (GhVec4){ sc->cam_pos.x, sc->cam_pos.y, sc->cam_pos.z, sc->time };
        cb->light_dir = (GhVec4){ light_dir.x, light_dir.y, light_dir.z, (float)session->settings.wood_theme };
        cb->player_col = (GhVec4){ p_pal.caustic.x, p_pal.caustic.y, p_pal.caustic.z, (float)session->selected_cell };
        cb->ai_col = (GhVec4){ a_pal.caustic.x, a_pal.caustic.y, a_pal.caustic.z, (float)session->hovered_cell };

        for (int i = 0; i < GH_TOTAL_MARBLES; ++i) {
            const GhMarbleVisual *mv = &session->marbles[i];
            const GhMarblePalette *pal = (mv->side == GH_SIDE_PLAYER) ? &p_pal : &a_pal;
            cb->marble_pos[i] = (GhVec4){ mv->pos.x, mv->pos.y, mv->pos.z, GH_MARBLE_RADIUS };
            cb->marble_col[i] = (GhVec4){ pal->caustic.x, pal->caustic.y, pal->caustic.z, (float)mv->side };
        }

        int vcount = 0;
        if (session->selected_cell >= 0 && session->winner == GH_SIDE_NONE) {
            for (int i = 0; i < session->selected_move_count && vcount < 32; ++i) {
                int to_cell = session->selected_moves[i].to;
                const GhCellInfo *c = gh_board_cell(to_cell);
                bool is_hov = (i == session->hovered_move_idx) ||
                              (session->hint_active && session->hint_move.to == to_cell);
                cb->valid_pos[vcount++] = (GhVec4){
                    c->x, c->z,
                    is_hov ? 1.0f : 0.0f,
                    session->selected_moves[i].is_jump ? 1.0f : 0.0f
                };
            }
        }
        cb->hint_cells = (GhVec4){
            session->hint_active ? (float)session->hint_move.from : -1.0f,
            session->hint_active ? (float)session->hint_move.to : -1.0f,
            session->hint_active ? 1.0f : 0.0f,
            (float)vcount
        };
        ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)sc->board_cb, 0);
    }

    UINT stride = sizeof(GhBoardVert), offset = 0;
    ID3D11DeviceContext_OMSetDepthStencilState(ctx, sc->ds_write, 0);
    ID3D11DeviceContext_OMSetBlendState(ctx, sc->bs_opaque, blend_f, 0xFFFFFFFFu);
    ID3D11DeviceContext_IASetInputLayout(ctx, sc->board_il);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_IASetVertexBuffers(ctx, 0, 1, &sc->board_vb, &stride, &offset);
    ID3D11DeviceContext_VSSetShader(ctx, sc->board_vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(ctx, sc->board_ps, NULL, 0);
    ID3D11DeviceContext_VSSetConstantBuffers(ctx, 0, 1, &sc->board_cb);
    ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &sc->board_cb);
    ID3D11DeviceContext_Draw(ctx, sc->board_vert_count, 0);

    /* ---- Pass 2: Analytic Ray-Traced Cat's-Eye Glass Marbles (back-to-front sorted) ---- */
    int order[GH_TOTAL_MARBLES];
    float dist2[GH_TOTAL_MARBLES];
    for (int i = 0; i < GH_TOTAL_MARBLES; ++i) {
        order[i] = i;
        GhVec3 d = gh_v3_sub(session->marbles[i].pos, sc->cam_pos);
        dist2[i] = gh_v3_dot(d, d);
    }
    for (int i = 1; i < GH_TOTAL_MARBLES; ++i) {
        int key = order[i];
        float kd = dist2[key];
        int j = i - 1;
        while (j >= 0 && dist2[order[j]] < kd) {
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = key;
    }

    stride = sizeof(GhMarbleVert);
    ID3D11DeviceContext_OMSetDepthStencilState(ctx, sc->ds_read_only, 0);
    ID3D11DeviceContext_OMSetBlendState(ctx, sc->bs_alpha, blend_f, 0xFFFFFFFFu);
    ID3D11DeviceContext_IASetInputLayout(ctx, sc->marble_il);
    ID3D11DeviceContext_IASetVertexBuffers(ctx, 0, 1, &sc->marble_vb, &stride, &offset);
    ID3D11DeviceContext_VSSetShader(ctx, sc->marble_vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(ctx, sc->marble_ps, NULL, 0);
    ID3D11DeviceContext_VSSetConstantBuffers(ctx, 0, 1, &sc->marble_cb);
    ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &sc->marble_cb);

    for (int k = 0; k < GH_TOTAL_MARBLES; ++k) {
        int idx = order[k];
        const GhMarbleVisual *mv = &session->marbles[idx];
        const GhMarblePalette *pal = (mv->side == GH_SIDE_PLAYER) ? &p_pal : &a_pal;

        /* Apply subtle post-landing damped wobble on top of resting 3D orientation */
        GhQuat q = mv->orient;
        if (mv->wobble_amp > 0.001f) {
            float ang = sinf(mv->wobble_phase) * mv->wobble_amp;
            GhQuat wq = gh_quat_from_axis_angle(mv->wobble_axis, ang);
            q = gh_quat_norm(gh_quat_mul(wq, q));
        }

        float sel_glow = 0.0f;
        if (mv->cell == session->selected_cell && session->winner == GH_SIDE_NONE) {
            sel_glow = 0.85f + 0.15f * sinf(sc->time * 5.0f);
        } else if (mv->cell == session->hovered_cell && mv->side == GH_SIDE_PLAYER &&
                   gh_session_is_player_interactive(session)) {
            sel_glow = 0.42f;
        } else if (session->hint_active && mv->cell == session->hint_move.from) {
            sel_glow = 0.70f + 0.30f * sinf(sc->time * 6.0f);
        }

        if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)sc->marble_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
            GhMarbleCB *mcb = (GhMarbleCB *)map.pData;
            mcb->view_proj = sc->view_proj;
            mcb->cam_pos = (GhVec4){ sc->cam_pos.x, sc->cam_pos.y, sc->cam_pos.z, sc->time };
            mcb->cam_right = (GhVec4){ sc->cam_right.x, sc->cam_right.y, sc->cam_right.z, 0.0f };
            mcb->cam_up = (GhVec4){ sc->cam_up.x, sc->cam_up.y, sc->cam_up.z, 0.0f };
            mcb->light_dir = (GhVec4){ light_dir.x, light_dir.y, light_dir.z, (float)session->settings.wood_theme };
            mcb->sphere_pos = (GhVec4){ mv->pos.x, mv->pos.y, mv->pos.z, GH_MARBLE_RADIUS };
            mcb->color_core = (GhVec4){ pal->core.x, pal->core.y, pal->core.z, sel_glow };
            mcb->color_edge = (GhVec4){ pal->edge.x, pal->edge.y, pal->edge.z, 0.0f };
            mcb->quat = (GhVec4){ q.x, q.y, q.z, q.w };
            ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)sc->marble_cb, 0);
        }
        ID3D11DeviceContext_Draw(ctx, 6, 0);
    }

    /* ---- Pass 3: Luminous 3D Preview Arcs, AI Move Trail & Victory Sparkles ---- */
    GhEffectVert *ev = NULL;
    UINT ev_count = 0;
    if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)sc->effect_vb, 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
        ev = (GhEffectVert *)map.pData;

        /* AI (or player) recent move fading trail */
        if (session->last_move_valid && session->last_move_age < 4.2f) {
            float fade = 1.0f - gh_smoothstep(2.0f, 4.2f, session->last_move_age);
            if (fade > 0.02f) {
                const GhMarblePalette *tp = (session->last_move_side == GH_SIDE_PLAYER) ? &p_pal : &a_pal;
                GhVec4 tc = { tp->edge.x, tp->edge.y, tp->edge.z, fade * 0.52f };
                append_move_arcs(ev, &ev_count, sc->effect_vb_cap, &session->last_move, tc, 0.11f, sc->cam_pos);
            }
        }

        /* Hint recommended move glowing arc */
        if (session->hint_active && session->winner == GH_SIDE_NONE) {
            float pulse = 0.68f + 0.28f * sinf(sc->time * 5.2f);
            GhVec4 hc = { 0.42f, 0.96f, 0.84f, pulse * 0.85f };
            append_move_arcs(ev, &ev_count, sc->effect_vb_cap, &session->hint_move, hc, 0.14f, sc->cam_pos);
        }

        /* Hovered legal destination preview arc */
        if (session->selected_cell >= 0 && session->hovered_move_idx >= 0 && session->winner == GH_SIDE_NONE) {
            const GhMove *hm = &session->selected_moves[session->hovered_move_idx];
            GhVec4 pc = { 1.00f, 0.86f, 0.36f, 0.92f };
            append_move_arcs(ev, &ev_count, sc->effect_vb_cap, hm, pc, 0.15f, sc->cam_pos);
        }

        /* Victory floating glass-prism sparkles */
        if (session->winner == GH_SIDE_PLAYER) {
            for (int i = 0; i < 36; ++i) {
                float seed = (float)i * 1.6180339f;
                float cycle = fmodf(session->victory_time * 0.65f + seed, 1.0f);
                float ang = seed * GH_TAU * 3.1f + session->victory_time * 0.35f;
                float rad = 1.2f + fmodf(seed * 7.3f, 5.8f);
                float sx = cosf(ang) * rad;
                float sz = sinf(ang) * rad;
                float sy = 0.3f + cycle * 4.2f;
                float alpha = sinf(cycle * GH_PI) * 0.85f;
                GhVec4 sc_col = (i % 3 == 0)
                    ? (GhVec4){ 1.0f, 0.88f, 0.42f, alpha }
                    : ((i % 3 == 1) ? (GhVec4){ p_pal.edge.x, p_pal.edge.y, p_pal.edge.z, alpha }
                                    : (GhVec4){ 0.85f, 0.96f, 1.0f, alpha });
                append_sparkle(ev, &ev_count, sc->effect_vb_cap,
                               gh_v3(sx, sy, sz), 0.14f + 0.08f * sinf(seed * 11.0f),
                               sc_col, sc->cam_right, sc->cam_up);
            }
        }

        ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)sc->effect_vb, 0);
    }

    if (ev_count > 0) {
        if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)sc->effect_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
            GhEffectCB *ecb = (GhEffectCB *)map.pData;
            ecb->view_proj = sc->view_proj;
            ecb->params = (GhVec4){ sc->time, 0.0f, 0.0f, 0.0f };
            ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)sc->effect_cb, 0);
        }

        stride = sizeof(GhEffectVert);
        ID3D11DeviceContext_OMSetBlendState(ctx, sc->bs_additive, blend_f, 0xFFFFFFFFu);
        ID3D11DeviceContext_IASetInputLayout(ctx, sc->effect_il);
        ID3D11DeviceContext_IASetVertexBuffers(ctx, 0, 1, &sc->effect_vb, &stride, &offset);
        ID3D11DeviceContext_VSSetShader(ctx, sc->effect_vs, NULL, 0);
        ID3D11DeviceContext_PSSetShader(ctx, sc->effect_ps, NULL, 0);
        ID3D11DeviceContext_VSSetConstantBuffers(ctx, 0, 1, &sc->effect_cb);
        ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &sc->effect_cb);
        ID3D11DeviceContext_Draw(ctx, ev_count, 0);
    }
}

int gh_scene_pick_cell(const GhScene *sc, const GhSession *session, float px, float py, float vp_w, float vp_h) {
    if (!sc->valid || vp_w <= 1.0f || vp_h <= 1.0f) return -1;

    float ndc_x = (px / vp_w) * 2.0f - 1.0f;
    float ndc_y = 1.0f - (py / vp_h) * 2.0f;
    GhRay ray = gh_ray_from_ndc(ndc_x, ndc_y, sc->inv_view_proj, sc->cam_pos);

    /* 1. Check direct ray-sphere hit on player marbles (generous touch radius) */
    int best_marble_cell = -1;
    float best_t = 1e9f;
    for (int i = 0; i < GH_TOTAL_MARBLES; ++i) {
        const GhMarbleVisual *mv = &session->marbles[i];
        float t = 0.0f;
        if (gh_ray_intersect_sphere(ray, mv->pos, GH_MARBLE_RADIUS * 1.15f, &t)) {
            if (t < best_t) {
                best_t = t;
                best_marble_cell = mv->cell;
            }
        }
    }
    if (best_marble_cell >= 0) return best_marble_cell;

    /* 2. Intersect top plane of wooden board and pick nearest dimple */
    GhVec3 hit;
    if (gh_ray_intersect_plane_y(ray, GH_BOARD_TOP_Y, &hit)) {
        return gh_board_nearest_cell(hit.x, hit.z, 0.56f);
    }
    return -1;
}

bool gh_scene_project(const GhScene *sc, GhVec3 world_pos, float vp_w, float vp_h, float *out_x, float *out_y) {
    GhVec4 clip = gh_mat4_mul_v4(sc->view_proj, (GhVec4){ world_pos.x, world_pos.y, world_pos.z, 1.0f });
    if (clip.w <= 1e-4f) return false;
    float nx = clip.x / clip.w;
    float ny = clip.y / clip.w;
    *out_x = (nx * 0.5f + 0.5f) * vp_w;
    *out_y = (0.5f - ny * 0.5f) * vp_h;
    return true;
}
