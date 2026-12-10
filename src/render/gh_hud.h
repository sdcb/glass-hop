#ifndef GH_HUD_H
#define GH_HUD_H

#include "core/gh_types.h"
#include "game/gh_session.h"
#include "render/gh_d3d11.h"
#include "render/gh_scene.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum GhHudAction {
    GH_HUD_ACT_NONE = 0,
    GH_HUD_ACT_HINT,
    GH_HUD_ACT_UNDO,
    GH_HUD_ACT_CAMERA,
    GH_HUD_ACT_TOGGLE_SFX,
    GH_HUD_ACT_TOGGLE_BGM,
    GH_HUD_ACT_TOGGLE_SETTINGS,
    GH_HUD_ACT_NEW_GAME,
    GH_HUD_ACT_SET_DIFFICULTY,
    GH_HUD_ACT_SET_LONG_JUMP,
    GH_HUD_ACT_SET_AI_FIRST,
    GH_HUD_ACT_SET_WOOD,
    GH_HUD_ACT_SET_COLOR,
    GH_HUD_ACT_SET_SFX_VOL,
    GH_HUD_ACT_SET_BGM_VOL,
    GH_HUD_ACT_DISMISS_VICTORY
} GhHudAction;

typedef struct GhHudEvent {
    GhHudAction action;
    int int_val;
    float float_val;
} GhHudEvent;

typedef struct GhHudRect {
    float x, y, w, h;
} GhHudRect;

typedef struct GhHudButton {
    GhHudRect rect;
    GhHudAction action;
    int int_val;
    bool enabled;
    bool active;
    bool is_slider;
    const wchar_t *label;
    uint32_t swatch_rgba; /* non-zero for color/wood swatches */
} GhHudButton;

#define GH_HUD_MAX_BUTTONS 48

typedef struct GhHud {
    GH_IDWriteTextFormat *tf_title;
    GH_IDWriteTextFormat *tf_heading;
    GH_IDWriteTextFormat *tf_body;
    GH_IDWriteTextFormat *tf_body_left;
    GH_IDWriteTextFormat *tf_small;
    GH_IDWriteTextFormat *tf_badge;
    GH_ID2D1SolidColorBrush *brush;
    GH_ID2D1RenderTarget *brush_owner;

    bool settings_open;
    bool victory_dismissed;
    float settings_anim; /* 0..1 slide */
    float hover_x;
    float hover_y;
    int hovered_btn;
    int dragging_slider; /* -1 none, 0 sfx, 1 bgm */

    wchar_t toast_text[128];
    float toast_timer;

    GhHudButton buttons[GH_HUD_MAX_BUTTONS];
    int button_count;
    GhHudRect settings_panel_rect;
    GhHudRect victory_panel_rect;
    GhHudRect sfx_slider_rect;
    GhHudRect bgm_slider_rect;
    GhHudRect top_bar_rect;
    GhHudRect bottom_bar_rect;

    float last_w;
    float last_h;
    bool valid;
} GhHud;

bool gh_hud_init(GhHud *hud, GhD3D11 *d3d);
void gh_hud_destroy(GhHud *hud);
void gh_hud_invalidate_target(GhHud *hud);

void gh_hud_show_toast(GhHud *hud, const wchar_t *text, float duration_sec);
void gh_hud_update(GhHud *hud, const GhSession *session, float dt);

/* Layout and render HUD onto the active D2D render target (in DIPs / pixels) */
void gh_hud_render(
    GhHud *hud,
    GhD3D11 *d3d,
    const GhScene *scene,
    const GhSession *session,
    float dpi_scale);

/* Pointer interaction (in logical DIPs matching render coordinates).
   Returns true if the HUD consumed the event so the 3D board shouldn't react. */
bool gh_hud_on_mouse_move(GhHud *hud, float x, float y, GhHudEvent *out_evt);
bool gh_hud_on_mouse_down(GhHud *hud, float x, float y, GhHudEvent *out_evt);
void gh_hud_on_mouse_up(GhHud *hud);
bool gh_hud_point_over_ui(const GhHud *hud, float x, float y);

#endif /* GH_HUD_H */
