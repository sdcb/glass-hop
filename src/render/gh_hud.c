#include "render/gh_hud.h"
#include "game/gh_board.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static D2D1_COLOR_F rgba_u32(uint32_t hex, float alpha) {
    D2D1_COLOR_F c;
    c.r = (float)((hex >> 16) & 0xFF) / 255.0f;
    c.g = (float)((hex >> 8) & 0xFF) / 255.0f;
    c.b = (float)(hex & 0xFF) / 255.0f;
    c.a = alpha;
    return c;
}

static uint32_t marble_hex_color(GhMarbleColor c) {
    switch (c) {
        case GH_COLOR_RUBY:     return 0xE63434u;
        case GH_COLOR_SAPPHIRE: return 0x2684FFu;
        case GH_COLOR_EMERALD:  return 0x22C468u;
        case GH_COLOR_AMBER:    return 0xF5A41Cu;
        case GH_COLOR_AMETHYST: return 0xA84AF0u;
        default:                return 0xE63434u;
    }
}

static uint32_t wood_hex_color(GhWoodTheme w) {
    switch (w) {
        case GH_WOOD_WALNUT: return 0x5C341Du;
        case GH_WOOD_MAPLE:  return 0xC99862u;
        case GH_WOOD_BAMBOO: return 0xB89A58u;
        default:             return 0x5C341Du;
    }
}

static bool rect_contains(GhHudRect r, float x, float y) {
    return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
}

static D2D1_RECT_F to_d2d_rect(GhHudRect r) {
    D2D1_RECT_F out = { r.x, r.y, r.x + r.w, r.y + r.h };
    return out;
}

static void fill_rrect(
    GH_ID2D1RenderTarget *rt,
    GH_ID2D1SolidColorBrush *br,
    GhHudRect r,
    float radius,
    D2D1_COLOR_F col)
{
    br->lpVtbl->SetColor(br, &col);
    D2D1_ROUNDED_RECT rr;
    rr.rect = to_d2d_rect(r);
    rr.radiusX = radius;
    rr.radiusY = radius;
    rt->lpVtbl->FillRoundedRectangle(rt, &rr, (GH_ID2D1Brush *)br);
}

static void draw_rrect(
    GH_ID2D1RenderTarget *rt,
    GH_ID2D1SolidColorBrush *br,
    GhHudRect r,
    float radius,
    float stroke,
    D2D1_COLOR_F col)
{
    br->lpVtbl->SetColor(br, &col);
    D2D1_ROUNDED_RECT rr;
    rr.rect = to_d2d_rect(r);
    rr.radiusX = radius;
    rr.radiusY = radius;
    rt->lpVtbl->DrawRoundedRectangle(rt, &rr, (GH_ID2D1Brush *)br, stroke, NULL);
}

static void draw_text_box(
    GH_ID2D1RenderTarget *rt,
    GH_ID2D1SolidColorBrush *br,
    GH_IDWriteTextFormat *tf,
    const wchar_t *text,
    GhHudRect r,
    D2D1_COLOR_F col)
{
    if (!tf || !text) return;
    br->lpVtbl->SetColor(br, &col);
    D2D1_RECT_F dr = to_d2d_rect(r);
    rt->lpVtbl->DrawText(rt, text, (UINT)wcslen(text), tf, &dr, (GH_ID2D1Brush *)br,
                         D2D1_DRAW_TEXT_OPTIONS_CLIP, DWRITE_MEASURING_MODE_NATURAL);
}

static void draw_marble_badge(
    GH_ID2D1RenderTarget *rt,
    GH_ID2D1SolidColorBrush *br,
    float cx, float cy, float r,
    uint32_t hex_col,
    bool active_ring)
{
    if (active_ring) {
        D2D1_COLOR_F glow = rgba_u32(0xFFD97Au, 0.45f);
        br->lpVtbl->SetColor(br, &glow);
        D2D1_ELLIPSE e0 = { { cx, cy }, r + 4.5f, r + 4.5f };
        rt->lpVtbl->FillEllipse(rt, &e0, (GH_ID2D1Brush *)br);
    }

    /* Outer dark rim */
    D2D1_COLOR_F dark = rgba_u32(hex_col, 0.95f);
    dark.r *= 0.48f; dark.g *= 0.48f; dark.b *= 0.48f;
    br->lpVtbl->SetColor(br, &dark);
    D2D1_ELLIPSE e1 = { { cx, cy }, r, r };
    rt->lpVtbl->FillEllipse(rt, &e1, (GH_ID2D1Brush *)br);

    /* Vivid jewel core */
    D2D1_COLOR_F body = rgba_u32(hex_col, 1.0f);
    br->lpVtbl->SetColor(br, &body);
    D2D1_ELLIPSE e2 = { { cx - r * 0.08f, cy + r * 0.06f }, r * 0.78f, r * 0.78f };
    rt->lpVtbl->FillEllipse(rt, &e2, (GH_ID2D1Brush *)br);

    /* Cat's-eye petal accent */
    D2D1_COLOR_F leaf = { gh_clampf(body.r + 0.35f, 0, 1), gh_clampf(body.g + 0.35f, 0, 1), gh_clampf(body.b + 0.35f, 0, 1), 0.75f };
    br->lpVtbl->SetColor(br, &leaf);
    D2D1_ELLIPSE e3 = { { cx, cy }, r * 0.56f, r * 0.22f };
    rt->lpVtbl->FillEllipse(rt, &e3, (GH_ID2D1Brush *)br);

    /* Specular glass highlight */
    D2D1_COLOR_F spec = { 1.0f, 0.99f, 0.96f, 0.88f };
    br->lpVtbl->SetColor(br, &spec);
    D2D1_ELLIPSE e4 = { { cx - r * 0.32f, cy - r * 0.34f }, r * 0.24f, r * 0.18f };
    rt->lpVtbl->FillEllipse(rt, &e4, (GH_ID2D1Brush *)br);
}

static bool create_tf(
    GH_IDWriteFactory *dw,
    float size,
    GH_DWRITE_FONT_WEIGHT weight,
    GH_DWRITE_TEXT_ALIGNMENT halign,
    GH_IDWriteTextFormat **out)
{
    HRESULT hr = dw->lpVtbl->CreateTextFormat(
        dw, L"Microsoft YaHei UI", NULL, weight,
        GH_DWRITE_FONT_STYLE_NORMAL, GH_DWRITE_FONT_STRETCH_NORMAL,
        size, L"zh-CN", out);
    if (FAILED(hr)) {
        hr = dw->lpVtbl->CreateTextFormat(
            dw, L"Segoe UI", NULL, weight,
            GH_DWRITE_FONT_STYLE_NORMAL, GH_DWRITE_FONT_STRETCH_NORMAL,
            size, L"en-US", out);
    }
    if (SUCCEEDED(hr) && *out) {
        (*out)->lpVtbl->SetTextAlignment(*out, halign);
        (*out)->lpVtbl->SetParagraphAlignment(*out, GH_DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        (*out)->lpVtbl->SetWordWrapping(*out, GH_DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    return SUCCEEDED(hr);
}

bool gh_hud_init(GhHud *hud, GhD3D11 *d3d) {
    memset(hud, 0, sizeof(*hud));
    hud->hovered_btn = -1;
    hud->dragging_slider = -1;

    if (!d3d || !d3d->dwrite_factory) return false;
    GH_IDWriteFactory *dw = d3d->dwrite_factory;

    bool ok = true;
    ok &= create_tf(dw, 30.0f, GH_DWRITE_FONT_WEIGHT_BOLD, GH_DWRITE_TEXT_ALIGNMENT_CENTER, &hud->tf_title);
    ok &= create_tf(dw, 18.5f, GH_DWRITE_FONT_WEIGHT_SEMI_BOLD, GH_DWRITE_TEXT_ALIGNMENT_CENTER, &hud->tf_heading);
    ok &= create_tf(dw, 15.0f, GH_DWRITE_FONT_WEIGHT_SEMI_BOLD, GH_DWRITE_TEXT_ALIGNMENT_CENTER, &hud->tf_body);
    ok &= create_tf(dw, 14.5f, GH_DWRITE_FONT_WEIGHT_SEMI_BOLD, GH_DWRITE_TEXT_ALIGNMENT_LEADING, &hud->tf_body_left);
    ok &= create_tf(dw, 13.0f, GH_DWRITE_FONT_WEIGHT_NORMAL, GH_DWRITE_TEXT_ALIGNMENT_CENTER, &hud->tf_small);
    ok &= create_tf(dw, 12.5f, GH_DWRITE_FONT_WEIGHT_BOLD, GH_DWRITE_TEXT_ALIGNMENT_CENTER, &hud->tf_badge);

    hud->valid = ok;
    return ok;
}

void gh_hud_invalidate_target(GhHud *hud) {
    GH_SAFE_RELEASE(hud->brush);
    hud->brush_owner = NULL;
}

void gh_hud_destroy(GhHud *hud) {
    gh_hud_invalidate_target(hud);
    GH_SAFE_RELEASE(hud->tf_badge);
    GH_SAFE_RELEASE(hud->tf_small);
    GH_SAFE_RELEASE(hud->tf_body_left);
    GH_SAFE_RELEASE(hud->tf_body);
    GH_SAFE_RELEASE(hud->tf_heading);
    GH_SAFE_RELEASE(hud->tf_title);
    hud->valid = false;
}

void gh_hud_show_toast(GhHud *hud, const wchar_t *text, float duration_sec) {
    if (!text) return;
    wcsncpy(hud->toast_text, text, 127);
    hud->toast_text[127] = L'\0';
    hud->toast_timer = duration_sec;
}

void gh_hud_update(GhHud *hud, const GhSession *session, float dt) {
    if (hud->toast_timer > 0.0f) {
        hud->toast_timer -= dt;
        if (hud->toast_timer < 0.0f) hud->toast_timer = 0.0f;
    }

    if (session->winner == GH_SIDE_NONE) {
        hud->victory_dismissed = false;
    }

    float target = hud->settings_open ? 1.0f : 0.0f;
    float k = 1.0f - expf(-14.0f * gh_clampf(dt, 0.0f, 0.05f));
    hud->settings_anim = gh_lerpf(hud->settings_anim, target, k);
    if (fabsf(hud->settings_anim - target) < 0.002f) {
        hud->settings_anim = target;
    }
}

static void add_button(
    GhHud *hud,
    GhHudRect rect,
    GhHudAction action,
    int int_val,
    bool enabled,
    bool active,
    const wchar_t *label,
    uint32_t swatch_rgba)
{
    if (hud->button_count >= GH_HUD_MAX_BUTTONS) return;
    GhHudButton *b = &hud->buttons[hud->button_count++];
    b->rect = rect;
    b->action = action;
    b->int_val = int_val;
    b->enabled = enabled;
    b->active = active;
    b->is_slider = false;
    b->label = label;
    b->swatch_rgba = swatch_rgba;
}

static void draw_pill_button(
    GH_ID2D1RenderTarget *rt,
    GH_ID2D1SolidColorBrush *br,
    GH_IDWriteTextFormat *tf,
    const GhHudButton *b,
    bool hovered)
{
    D2D1_COLOR_F bg;
    D2D1_COLOR_F border;
    D2D1_COLOR_F txt;

    if (!b->enabled) {
        bg = rgba_u32(0x281B12u, 0.48f);
        border = rgba_u32(0xD8B884u, 0.14f);
        txt = rgba_u32(0xC8B294u, 0.42f);
    } else if (b->active) {
        bg = hovered ? rgba_u32(0xC98834u, 0.95f) : rgba_u32(0xB47328u, 0.90f);
        border = rgba_u32(0xFFE09Au, 0.88f);
        txt = rgba_u32(0xFFF9EEu, 1.0f);
    } else if (hovered) {
        bg = rgba_u32(0x4E3321u, 0.94f);
        border = rgba_u32(0xF5D28Cu, 0.72f);
        txt = rgba_u32(0xFFF6E6u, 1.0f);
    } else {
        bg = rgba_u32(0x322116u, 0.84f);
        border = rgba_u32(0xD8B478u, 0.34f);
        txt = rgba_u32(0xF5E5CCu, 0.95f);
    }

    float rad = b->rect.h * 0.46f;
    fill_rrect(rt, br, b->rect, rad, bg);
    draw_rrect(rt, br, b->rect, rad, b->active ? 1.5f : 1.0f, border);
    draw_text_box(rt, br, tf, b->label, b->rect, txt);
}

static void draw_slider(
    GH_ID2D1RenderTarget *rt,
    GH_ID2D1SolidColorBrush *br,
    GhHudRect r,
    float value,
    bool hovered)
{
    float track_h = 8.0f;
    float ty = r.y + (r.h - track_h) * 0.5f;
    GhHudRect track = { r.x, ty, r.w, track_h };
    fill_rrect(rt, br, track, 4.0f, rgba_u32(0x1C120Bu, 0.85f));
    draw_rrect(rt, br, track, 4.0f, 1.0f, rgba_u32(0xD8B478u, 0.25f));

    float v = gh_clampf(value, 0.0f, 1.0f);
    GhHudRect fill = { r.x, ty, r.w * v, track_h };
    if (fill.w > 2.0f) {
        fill_rrect(rt, br, fill, 4.0f, rgba_u32(0xE29F3Fu, 0.95f));
    }

    float kx = r.x + r.w * v;
    float ky = r.y + r.h * 0.5f;
    float kr = hovered ? 9.5f : 8.2f;
    D2D1_COLOR_F knob_col = rgba_u32(0xFFF3D6u, 1.0f);
    br->lpVtbl->SetColor(br, &knob_col);
    D2D1_ELLIPSE e = { { kx, ky }, kr, kr };
    rt->lpVtbl->FillEllipse(rt, &e, (GH_ID2D1Brush *)br);
    D2D1_COLOR_F ring = rgba_u32(0xC98834u, 0.95f);
    br->lpVtbl->SetColor(br, &ring);
    rt->lpVtbl->DrawEllipse(rt, &e, (GH_ID2D1Brush *)br, 2.0f, NULL);
}

static const wchar_t *difficulty_label(GhDifficulty d) {
    switch (d) {
        case GH_DIFF_EASY:   return L"轻松";
        case GH_DIFF_NORMAL: return L"普通";
        case GH_DIFF_HARD:   return L"高手";
        default:             return L"普通";
    }
}

void gh_hud_render(
    GhHud *hud,
    GhD3D11 *d3d,
    const GhScene *scene,
    const GhSession *session,
    float dpi_scale)
{
    if (!hud->valid || !d3d->d2d_rt) return;

    GH_ID2D1RenderTarget *rt = d3d->d2d_rt;
    if (hud->brush_owner != rt) {
        GH_SAFE_RELEASE(hud->brush);
        D2D1_COLOR_F white = { 1.0f, 1.0f, 1.0f, 1.0f };
        if (FAILED(rt->lpVtbl->CreateSolidColorBrush(rt, &white, NULL, &hud->brush))) {
            return;
        }
        hud->brush_owner = rt;
    }
    GH_ID2D1SolidColorBrush *br = hud->brush;

    float inv_dpi = (dpi_scale > 0.2f) ? (1.0f / dpi_scale) : 1.0f;
    float w = (float)d3d->width * inv_dpi;
    float h = (float)d3d->height * inv_dpi;
    hud->last_w = w;
    hud->last_h = h;
    hud->button_count = 0;

    /* D2D render target is already configured with physical DPI (r->dpi),
     * so all coordinates in [0..w, 0..h] are in DIPs — keep identity transform! */
    D2D1_MATRIX_3X2_F xf;
    memset(&xf, 0, sizeof(xf));
    xf.m[0][0] = 1.0f;
    xf.m[1][1] = 1.0f;
    rt->lpVtbl->SetTransform(rt, &xf);

    /* ---- 0. Projected 3D Multi-Hop Waypoint Number Badges on Board ---- */
    if (session->selected_cell >= 0 && session->hovered_move_idx >= 0 && session->winner == GH_SIDE_NONE) {
        const GhMove *hm = &session->selected_moves[session->hovered_move_idx];
        if (hm->is_jump && hm->path_len >= 3) {
            for (int k = 1; k < (int)hm->path_len; ++k) {
                const GhCellInfo *c = gh_board_cell(hm->path[k]);
                float sx = 0.0f, sy = 0.0f;
                if (gh_scene_project(scene, gh_v3(c->x, GH_BOARD_TOP_Y + 0.36f, c->z),
                                     (float)d3d->width, (float)d3d->height, &sx, &sy)) {
                    float lx = sx * inv_dpi;
                    float ly = sy * inv_dpi;
                    bool is_end = (k == (int)hm->path_len - 1);
                    float rad = is_end ? 12.5f : 10.5f;
                    D2D1_COLOR_F bg = is_end ? rgba_u32(0xE89F2Cu, 0.94f) : rgba_u32(0x362214u, 0.88f);
                    D2D1_COLOR_F rim = rgba_u32(0xFFF0B4u, 0.95f);
                    br->lpVtbl->SetColor(br, &bg);
                    D2D1_ELLIPSE e = { { lx, ly }, rad, rad };
                    rt->lpVtbl->FillEllipse(rt, &e, (GH_ID2D1Brush *)br);
                    br->lpVtbl->SetColor(br, &rim);
                    rt->lpVtbl->DrawEllipse(rt, &e, (GH_ID2D1Brush *)br, 1.5f, NULL);

                    wchar_t num[8];
                    swprintf(num, 8, L"%d", k);
                    GhHudRect nr = { lx - rad, ly - rad, rad * 2.0f, rad * 2.0f };
                    draw_text_box(rt, br, hud->tf_badge, num, nr, rgba_u32(0xFFFBF0u, 1.0f));
                }
            }

            /* Floating multi-hop pill label above final destination */
            const GhCellInfo *end_c = gh_board_cell(hm->to);
            float ex = 0.0f, ey = 0.0f;
            if (gh_scene_project(scene, gh_v3(end_c->x, GH_BOARD_TOP_Y + 0.85f, end_c->z),
                                 (float)d3d->width, (float)d3d->height, &ex, &ey)) {
                float lx = ex * inv_dpi;
                float ly = ey * inv_dpi - 26.0f;
                GhHudRect pr = { lx - 44.0f, ly - 14.0f, 88.0f, 26.0f };
                fill_rrect(rt, br, pr, 13.0f, rgba_u32(0x2A1A10u, 0.90f));
                draw_rrect(rt, br, pr, 13.0f, 1.2f, rgba_u32(0xFFD878u, 0.85f));
                wchar_t tag[24];
                swprintf(tag, 24, L"连跳 ×%d", (int)hm->path_len - 1);
                draw_text_box(rt, br, hud->tf_badge, tag, pr, rgba_u32(0xFFEAA0u, 1.0f));
            }
        }
    }

    /* ---- 1. Top Floating Status Bar ---- */
    float top_w = gh_clampf(w - 40.0f, 520.0f, 780.0f);
    float top_h = 56.0f;
    GhHudRect top_bar = { (w - top_w) * 0.5f, 14.0f, top_w, top_h };
    hud->top_bar_rect = top_bar;

    GhHudRect top_sh = { top_bar.x, top_bar.y + 4.0f, top_bar.w, top_bar.h };
    fill_rrect(rt, br, top_sh, 28.0f, rgba_u32(0x0B0603u, 0.36f));
    fill_rrect(rt, br, top_bar, 28.0f, rgba_u32(0x281A11u, 0.86f));
    draw_rrect(rt, br, top_bar, 28.0f, 1.25f, rgba_u32(0xE0BE82u, 0.42f));

    uint32_t p_hex = marble_hex_color(session->settings.player_color);
    uint32_t a_hex = marble_hex_color(gh_ai_color_for_player(session->settings.player_color));
    int p_done = gh_rules_count_in_target(&session->board, GH_SIDE_PLAYER);
    int a_done = gh_rules_count_in_target(&session->board, GH_SIDE_AI);

    bool p_active = (session->winner == GH_SIDE_NONE && session->turn == GH_SIDE_PLAYER);
    draw_marble_badge(rt, br, top_bar.x + 30.0f, top_bar.y + top_h * 0.5f, 12.5f, p_hex, p_active);
    wchar_t p_txt[32];
    swprintf(p_txt, 32, L"我方 %d/10", p_done);
    GhHudRect p_rect = { top_bar.x + 48.0f, top_bar.y, 108.0f, top_h };
    draw_text_box(rt, br, hud->tf_body_left, p_txt, p_rect, rgba_u32(0xFFF3DEu, 0.98f));

    wchar_t status_txt[96];
    D2D1_COLOR_F status_col = rgba_u32(0xFFE7B0u, 1.0f);
    if (session->winner == GH_SIDE_PLAYER) {
        wcscpy(status_txt, L"恭喜获胜 · 全部棋子已抵达对岸！");
        status_col = rgba_u32(0xFFE28Au, 1.0f);
    } else if (session->winner == GH_SIDE_AI) {
        wcscpy(status_txt, L"电脑率先抵达 · 再来一局吧");
        status_col = rgba_u32(0xE5CBB0u, 0.96f);
    } else if (session->ai_thinking || session->turn == GH_SIDE_AI) {
        wcscpy(status_txt, L"电脑思考中…");
        status_col = rgba_u32(0x9FD2FFu, 0.98f);
    } else if (session->selected_cell >= 0) {
        if (session->hovered_move_idx >= 0) {
            const GhMove *hm = &session->selected_moves[session->hovered_move_idx];
            if (hm->is_jump && hm->path_len >= 3) {
                swprintf(status_txt, 96, L"点击即可连跳 %d 步！", (int)hm->path_len - 1);
            } else {
                wcscpy(status_txt, L"点击此处落子");
            }
        } else {
            swprintf(status_txt, 96, L"已选棋子 · %d 个可落点", session->selected_move_count);
        }
    } else {
        swprintf(status_txt, 96, L"轮到你啦 · 第 %d 回合", session->turn_count + 1);
    }

    GhHudRect c_pill = { top_bar.x + 158.0f, top_bar.y + 8.0f, top_bar.w - 366.0f, top_h - 16.0f };
    fill_rrect(rt, br, c_pill, 20.0f, rgba_u32(0x1B100Au, 0.58f));
    draw_rrect(rt, br, c_pill, 20.0f, 1.0f,
               p_active ? rgba_u32(0xF0C46Au, 0.50f) : rgba_u32(0x7CB8F0u, 0.35f));
    draw_text_box(rt, br, hud->tf_heading, status_txt, c_pill, status_col);

    bool a_active = (session->winner == GH_SIDE_NONE && session->turn == GH_SIDE_AI);
    wchar_t a_txt[48];
    swprintf(a_txt, 48, L"电脑(%ls) %d/10", difficulty_label(session->settings.difficulty), a_done);
    GhHudRect a_rect = { top_bar.x + top_bar.w - 196.0f, top_bar.y, 150.0f, top_h };
    draw_text_box(rt, br, hud->tf_body, a_txt, a_rect, rgba_u32(0xE8D8C2u, 0.95f));
    draw_marble_badge(rt, br, top_bar.x + top_bar.w - 30.0f, top_bar.y + top_h * 0.5f, 12.5f, a_hex, a_active);

    if (w >= 960.0f) {
        GhHudRect title_r = { 20.0f, 16.0f, 160.0f, 30.0f };
        draw_text_box(rt, br, hud->tf_heading, L"琉璃跳棋", title_r, rgba_u32(0xF4DFB8u, 0.82f));
        GhHudRect sub_r = { 20.0f, 42.0f, 160.0f, 20.0f };
        draw_text_box(rt, br, hud->tf_small,
                      session->settings.long_jump ? L"GlassHop · 对称远跳" : L"GlassHop · 标准规则",
                      sub_r, rgba_u32(0xD8BC92u, 0.60f));
    }

    /* ---- 2. Bottom Floating Action Dock ---- */
    const int num_dock = 7;
    float btn_w = 88.0f;
    float btn_h = 40.0f;
    float gap = 9.0f;
    float pad_x = 14.0f;
    float dock_w = pad_x * 2.0f + num_dock * btn_w + (num_dock - 1) * gap;
    if (dock_w > w - 24.0f) {
        btn_w = (w - 24.0f - pad_x * 2.0f - (num_dock - 1) * gap) / (float)num_dock;
        dock_w = w - 24.0f;
    }
    float dock_h = 54.0f;
    GhHudRect dock = { (w - dock_w) * 0.5f, h - dock_h - 16.0f, dock_w, dock_h };
    hud->bottom_bar_rect = dock;

    GhHudRect dock_sh = { dock.x, dock.y + 4.0f, dock.w, dock.h };
    fill_rrect(rt, br, dock_sh, 27.0f, rgba_u32(0x090502u, 0.40f));
    fill_rrect(rt, br, dock, 27.0f, rgba_u32(0x281A11u, 0.86f));
    draw_rrect(rt, br, dock, 27.0f, 1.25f, rgba_u32(0xE0BE82u, 0.40f));

    bool can_hint = gh_session_is_player_interactive(session);
    bool can_undo = gh_session_can_undo(session);
    bool is_topdown = (session->settings.camera_mode == GH_CAM_TOP_DOWN);

    struct {
        GhHudAction act;
        const wchar_t *label;
        bool enabled;
        bool active;
    } dock_items[7] = {
        { GH_HUD_ACT_HINT,            L"提示一步", can_hint, session->hint_active },
        { GH_HUD_ACT_UNDO,            L"悔棋",     can_undo, false },
        { GH_HUD_ACT_CAMERA,          is_topdown ? L"俯视角" : L"3D 视角", true, is_topdown },
        { GH_HUD_ACT_TOGGLE_SFX,      session->settings.sfx_enabled ? L"音效 开" : L"音效 关", true, session->settings.sfx_enabled },
        { GH_HUD_ACT_TOGGLE_BGM,      session->settings.bgm_enabled ? L"音乐 开" : L"音乐 关", true, session->settings.bgm_enabled },
        { GH_HUD_ACT_TOGGLE_SETTINGS, L"设置",     true, hud->settings_open },
        { GH_HUD_ACT_NEW_GAME,        L"新局",     true, false }
    };

    float bx = dock.x + pad_x;
    float by = dock.y + (dock_h - btn_h) * 0.5f;
    for (int i = 0; i < num_dock; ++i) {
        int idx = hud->button_count;
        GhHudRect brct = { bx, by, btn_w, btn_h };
        add_button(hud, brct, dock_items[i].act, 0, dock_items[i].enabled, dock_items[i].active,
                   dock_items[i].label, 0);
        draw_pill_button(rt, br, hud->tf_body, &hud->buttons[idx], idx == hud->hovered_btn);
        bx += btn_w + gap;
    }

    /* ---- 3. Gentle Toast Notification ---- */
    if (hud->toast_timer > 0.0f && hud->toast_text[0] != L'\0') {
        float alpha = gh_clampf(hud->toast_timer * 2.5f, 0.0f, 1.0f);
        GhHudRect tr = { (w - 300.0f) * 0.5f, dock.y - 46.0f, 300.0f, 34.0f };
        fill_rrect(rt, br, tr, 17.0f, rgba_u32(0x21140Cu, 0.88f * alpha));
        draw_rrect(rt, br, tr, 17.0f, 1.0f, rgba_u32(0xF0CA7Cu, 0.55f * alpha));
        draw_text_box(rt, br, hud->tf_body, hud->toast_text, tr, rgba_u32(0xFFF3D8u, alpha));
    }

    /* ---- 4. Slide-Over Settings Drawer ---- */
    hud->settings_panel_rect = (GhHudRect){ 0, 0, 0, 0 };
    if (hud->settings_anim > 0.01f) {
        float pw = 352.0f;
        float ph = gh_clampf(h - 112.0f, 470.0f, 610.0f);
        float target_x = w - pw - 18.0f;
        float px = gh_lerpf(w + 24.0f, target_x, hud->settings_anim);
        float py = (h - ph) * 0.5f;
        GhHudRect panel = { px, py, pw, ph };
        hud->settings_panel_rect = panel;

        GhHudRect sh = { panel.x - 4.0f, panel.y + 6.0f, panel.w + 8.0f, panel.h + 6.0f };
        fill_rrect(rt, br, sh, 20.0f, rgba_u32(0x060301u, 0.45f * hud->settings_anim));
        fill_rrect(rt, br, panel, 18.0f, rgba_u32(0x261810u, 0.94f));
        draw_rrect(rt, br, panel, 18.0f, 1.4f, rgba_u32(0xE4C284u, 0.52f));

        float cx = panel.x + 22.0f;
        float cw = panel.w - 44.0f;
        float cy = panel.y + 16.0f;

        draw_text_box(rt, br, hud->tf_heading, L"游戏设置", (GhHudRect){ cx, cy, cw, 30.0f }, rgba_u32(0xFFF2D6u, 1.0f));
        cy += 38.0f;

        draw_text_box(rt, br, hud->tf_body_left, L"电脑难度", (GhHudRect){ cx, cy, cw, 22.0f }, rgba_u32(0xDEC39Cu, 0.92f));
        cy += 26.0f;
        const wchar_t *diff_names[3] = { L"轻松陪伴", L"标准对弈", L"高手挑战" };
        float seg3_w = (cw - 14.0f) / 3.0f;
        for (int i = 0; i < 3; ++i) {
            int idx = hud->button_count;
            GhHudRect r = { cx + i * (seg3_w + 7.0f), cy, seg3_w, 34.0f };
            add_button(hud, r, GH_HUD_ACT_SET_DIFFICULTY, i, true, (int)session->settings.difficulty == i, diff_names[i], 0);
            draw_pill_button(rt, br, hud->tf_small, &hud->buttons[idx], idx == hud->hovered_btn);
        }
        cy += 44.0f;

        draw_text_box(rt, br, hud->tf_body_left, L"跳法规则", (GhHudRect){ cx, cy, cw * 0.5f, 22.0f }, rgba_u32(0xDEC39Cu, 0.92f));
        cy += 26.0f;
        float seg2_w = (cw - 8.0f) * 0.5f;
        {
            int i0 = hud->button_count;
            add_button(hud, (GhHudRect){ cx, cy, seg2_w, 34.0f }, GH_HUD_ACT_SET_LONG_JUMP, 0, true, !session->settings.long_jump, L"标准隔邻跳", 0);
            draw_pill_button(rt, br, hud->tf_small, &hud->buttons[i0], i0 == hud->hovered_btn);

            int i1 = hud->button_count;
            add_button(hud, (GhHudRect){ cx + seg2_w + 8.0f, cy, seg2_w, 34.0f }, GH_HUD_ACT_SET_LONG_JUMP, 1, true, session->settings.long_jump, L"对称远跳", 0);
            draw_pill_button(rt, br, hud->tf_small, &hud->buttons[i1], i1 == hud->hovered_btn);
        }
        cy += 42.0f;

        draw_text_box(rt, br, hud->tf_body_left, L"先手设置（新局生效）", (GhHudRect){ cx, cy, cw, 22.0f }, rgba_u32(0xDEC39Cu, 0.92f));
        cy += 26.0f;
        {
            int i0 = hud->button_count;
            add_button(hud, (GhHudRect){ cx, cy, seg2_w, 32.0f }, GH_HUD_ACT_SET_AI_FIRST, 0, true, !session->settings.ai_first, L"我方先手", 0);
            draw_pill_button(rt, br, hud->tf_small, &hud->buttons[i0], i0 == hud->hovered_btn);

            int i1 = hud->button_count;
            add_button(hud, (GhHudRect){ cx + seg2_w + 8.0f, cy, seg2_w, 32.0f }, GH_HUD_ACT_SET_AI_FIRST, 1, true, session->settings.ai_first, L"电脑先手", 0);
            draw_pill_button(rt, br, hud->tf_small, &hud->buttons[i1], i1 == hud->hovered_btn);
        }
        cy += 42.0f;

        draw_text_box(rt, br, hud->tf_body_left, L"棋盘木质", (GhHudRect){ cx, cy, cw, 22.0f }, rgba_u32(0xDEC39Cu, 0.92f));
        cy += 26.0f;
        const wchar_t *wood_names[3] = { L"暖核桃木", L"浅枫木", L"原木竹" };
        for (int i = 0; i < 3; ++i) {
            int idx = hud->button_count;
            GhHudRect r = { cx + i * (seg3_w + 7.0f), cy, seg3_w, 34.0f };
            add_button(hud, r, GH_HUD_ACT_SET_WOOD, i, true, (int)session->settings.wood_theme == i, wood_names[i], wood_hex_color((GhWoodTheme)i));
            draw_pill_button(rt, br, hud->tf_small, &hud->buttons[idx], idx == hud->hovered_btn);
        }
        cy += 44.0f;

        draw_text_box(rt, br, hud->tf_body_left, L"我方弹珠颜色", (GhHudRect){ cx, cy, cw, 22.0f }, rgba_u32(0xDEC39Cu, 0.92f));
        cy += 28.0f;
        float sw_step = cw / 5.0f;
        for (int i = 0; i < GH_COLOR_COUNT; ++i) {
            int idx = hud->button_count;
            float sx = cx + sw_step * ((float)i + 0.5f);
            float sy = cy + 16.0f;
            GhHudRect r = { sx - 20.0f, sy - 20.0f, 40.0f, 40.0f };
            uint32_t col = marble_hex_color((GhMarbleColor)i);
            bool act = ((int)session->settings.player_color == i);
            add_button(hud, r, GH_HUD_ACT_SET_COLOR, i, true, act, L"", col);
            draw_marble_badge(rt, br, sx, sy, (idx == hud->hovered_btn) ? 15.5f : 14.0f, col, act);
        }
        cy += 44.0f;

        wchar_t sfx_lbl[32], bgm_lbl[32];
        swprintf(sfx_lbl, 32, L"音效音量  %d%%", (int)(session->settings.sfx_volume * 100.0f + 0.5f));
        swprintf(bgm_lbl, 32, L"背景音乐  %d%%", (int)(session->settings.bgm_volume * 100.0f + 0.5f));
        draw_text_box(rt, br, hud->tf_body_left, sfx_lbl, (GhHudRect){ cx, cy, cw, 20.0f }, rgba_u32(0xDEC39Cu, 0.92f));
        cy += 22.0f;
        hud->sfx_slider_rect = (GhHudRect){ cx + 4.0f, cy, cw - 8.0f, 22.0f };
        draw_slider(rt, br, hud->sfx_slider_rect, session->settings.sfx_volume,
                    rect_contains(hud->sfx_slider_rect, hud->hover_x, hud->hover_y) || hud->dragging_slider == 0);
        cy += 28.0f;

        draw_text_box(rt, br, hud->tf_body_left, bgm_lbl, (GhHudRect){ cx, cy, cw, 20.0f }, rgba_u32(0xDEC39Cu, 0.92f));
        cy += 22.0f;
        hud->bgm_slider_rect = (GhHudRect){ cx + 4.0f, cy, cw - 8.0f, 22.0f };
        draw_slider(rt, br, hud->bgm_slider_rect, session->settings.bgm_volume,
                    rect_contains(hud->bgm_slider_rect, hud->hover_x, hud->hover_y) || hud->dragging_slider == 1);
        cy += 34.0f;

        GhHudRect stats_r = { cx, cy, cw, 56.0f };
        fill_rrect(rt, br, stats_r, 12.0f, rgba_u32(0x1A100Au, 0.65f));
        draw_rrect(rt, br, stats_r, 12.0f, 1.0f, rgba_u32(0xD8B478u, 0.25f));
        wchar_t st1[64], st2[64];
        int win_rate = (session->stats.games_played > 0)
            ? ((session->stats.games_won * 100) / session->stats.games_played)
            : 0;
        swprintf(st1, 64, L"对局 %d 场 · 胜 %d 场（%d%%）", session->stats.games_played, session->stats.games_won, win_rate);
        if (session->stats.best_win_turns > 0) {
            swprintf(st2, 64, L"最快胜局 %d 回合 · 最长连跳 %d 步", session->stats.best_win_turns, session->stats.longest_chain_hops);
        } else {
            swprintf(st2, 64, L"最长单回合连跳：%d 步", session->stats.longest_chain_hops);
        }
        draw_text_box(rt, br, hud->tf_small, st1, (GhHudRect){ cx, cy + 6.0f, cw, 22.0f }, rgba_u32(0xF7E4C4u, 0.94f));
        draw_text_box(rt, br, hud->tf_small, st2, (GhHudRect){ cx, cy + 28.0f, cw, 22.0f }, rgba_u32(0xD2B48Cu, 0.85f));
    }

    /* ---- 5. Victory / Defeat Celebration Modal ---- */
    hud->victory_panel_rect = (GhHudRect){ 0, 0, 0, 0 };
    if (session->winner != GH_SIDE_NONE && !hud->victory_dismissed && session->victory_time >= 0.65f) {
        D2D1_COLOR_F dim = { 0.04f, 0.02f, 0.01f, 0.42f };
        br->lpVtbl->SetColor(br, &dim);
        D2D1_RECT_F full = { 0, 0, w, h };
        rt->lpVtbl->FillRectangle(rt, &full, (GH_ID2D1Brush *)br);

        float mw = 420.0f;
        float mh = 248.0f;
        GhHudRect modal = { (w - mw) * 0.5f, (h - mh) * 0.5f, mw, mh };
        hud->victory_panel_rect = modal;

        GhHudRect msh = { modal.x, modal.y + 8.0f, modal.w, modal.h };
        fill_rrect(rt, br, msh, 24.0f, rgba_u32(0x050201u, 0.55f));
        fill_rrect(rt, br, modal, 24.0f, rgba_u32(0x2A1A10u, 0.95f));
        draw_rrect(rt, br, modal, 24.0f, 1.8f,
                   session->winner == GH_SIDE_PLAYER ? rgba_u32(0xFFD878u, 0.88f) : rgba_u32(0x9BC4ECu, 0.65f));

        bool p_won = (session->winner == GH_SIDE_PLAYER);
        draw_marble_badge(rt, br, modal.x + mw * 0.5f, modal.y + 42.0f, 18.0f, p_won ? p_hex : a_hex, true);

        draw_text_box(rt, br, hud->tf_title,
                      p_won ? L"恭喜你赢啦！" : L"差一点就赢了！",
                      (GhHudRect){ modal.x + 20.0f, modal.y + 72.0f, mw - 40.0f, 44.0f },
                      p_won ? rgba_u32(0xFFE698u, 1.0f) : rgba_u32(0xF4DFC0u, 1.0f));

        wchar_t summary[96];
        swprintf(summary, 96, L"本局共走了 %d 回合 · 历史最长连跳 %d 步",
                 session->turn_count, session->stats.longest_chain_hops);
        draw_text_box(rt, br, hud->tf_body, summary,
                      (GhHudRect){ modal.x + 20.0f, modal.y + 122.0f, mw - 40.0f, 32.0f },
                      rgba_u32(0xEAD4B4u, 0.94f));

        float mb_w = 152.0f;
        float mb_h = 44.0f;
        float mb_y = modal.y + mh - 66.0f;
        int b1 = hud->button_count;
        add_button(hud, (GhHudRect){ modal.x + mw * 0.5f - mb_w - 10.0f, mb_y, mb_w, mb_h },
                   GH_HUD_ACT_NEW_GAME, 0, true, true, L"再来一局", 0);
        draw_pill_button(rt, br, hud->tf_body, &hud->buttons[b1], b1 == hud->hovered_btn);

        int b2 = hud->button_count;
        add_button(hud, (GhHudRect){ modal.x + mw * 0.5f + 10.0f, mb_y, mb_w, mb_h },
                   GH_HUD_ACT_DISMISS_VICTORY, 0, true, false, L"欣赏棋盘", 0);
        draw_pill_button(rt, br, hud->tf_body, &hud->buttons[b2], b2 == hud->hovered_btn);
    }

    D2D1_MATRIX_3X2_F ident;
    memset(&ident, 0, sizeof(ident));
    ident.m[0][0] = 1.0f;
    ident.m[1][1] = 1.0f;
    rt->lpVtbl->SetTransform(rt, &ident);
}

bool gh_hud_point_over_ui(const GhHud *hud, float x, float y) {
    if (hud->victory_panel_rect.w > 0.0f) return true;
    if (hud->settings_open && rect_contains(hud->settings_panel_rect, x, y)) return true;
    if (rect_contains(hud->top_bar_rect, x, y)) return true;
    if (rect_contains(hud->bottom_bar_rect, x, y)) return true;
    return false;
}

bool gh_hud_on_mouse_move(GhHud *hud, float x, float y, GhHudEvent *out_evt) {
    if (out_evt) memset(out_evt, 0, sizeof(*out_evt));
    hud->hover_x = x;
    hud->hover_y = y;

    if (hud->dragging_slider == 0 && hud->sfx_slider_rect.w > 1.0f) {
        float v = gh_clampf((x - hud->sfx_slider_rect.x) / hud->sfx_slider_rect.w, 0.0f, 1.0f);
        if (out_evt) {
            out_evt->action = GH_HUD_ACT_SET_SFX_VOL;
            out_evt->float_val = v;
        }
        return true;
    }
    if (hud->dragging_slider == 1 && hud->bgm_slider_rect.w > 1.0f) {
        float v = gh_clampf((x - hud->bgm_slider_rect.x) / hud->bgm_slider_rect.w, 0.0f, 1.0f);
        if (out_evt) {
            out_evt->action = GH_HUD_ACT_SET_BGM_VOL;
            out_evt->float_val = v;
        }
        return true;
    }

    hud->hovered_btn = -1;
    for (int i = hud->button_count - 1; i >= 0; --i) {
        if (hud->buttons[i].enabled && rect_contains(hud->buttons[i].rect, x, y)) {
            hud->hovered_btn = i;
            break;
        }
    }

    return gh_hud_point_over_ui(hud, x, y);
}

bool gh_hud_on_mouse_down(GhHud *hud, float x, float y, GhHudEvent *out_evt) {
    if (out_evt) memset(out_evt, 0, sizeof(*out_evt));
    hud->hover_x = x;
    hud->hover_y = y;

    /* Check sliders first when settings drawer is open */
    if (hud->settings_open && hud->settings_anim > 0.5f) {
        if (rect_contains(hud->sfx_slider_rect, x, y)) {
            hud->dragging_slider = 0;
            float v = gh_clampf((x - hud->sfx_slider_rect.x) / hud->sfx_slider_rect.w, 0.0f, 1.0f);
            if (out_evt) {
                out_evt->action = GH_HUD_ACT_SET_SFX_VOL;
                out_evt->float_val = v;
            }
            return true;
        }
        if (rect_contains(hud->bgm_slider_rect, x, y)) {
            hud->dragging_slider = 1;
            float v = gh_clampf((x - hud->bgm_slider_rect.x) / hud->bgm_slider_rect.w, 0.0f, 1.0f);
            if (out_evt) {
                out_evt->action = GH_HUD_ACT_SET_BGM_VOL;
                out_evt->float_val = v;
            }
            return true;
        }
    }

    /* Check buttons in reverse order (topmost modals first) */
    for (int i = hud->button_count - 1; i >= 0; --i) {
        if (rect_contains(hud->buttons[i].rect, x, y)) {
            if (hud->buttons[i].enabled && out_evt) {
                out_evt->action = hud->buttons[i].action;
                out_evt->int_val = hud->buttons[i].int_val;
            }
            return true;
        }
    }

    /* Clicking outside settings panel dismisses settings cleanly */
    if (hud->settings_open && !rect_contains(hud->settings_panel_rect, x, y) &&
        !rect_contains(hud->bottom_bar_rect, x, y)) {
        hud->settings_open = false;
        return true;
    }

    return gh_hud_point_over_ui(hud, x, y);
}

void gh_hud_on_mouse_up(GhHud *hud) {
    hud->dragging_slider = -1;
}
