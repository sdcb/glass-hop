#include "app/gh_app.h"
#include "audio/gh_audio.h"
#include "core/gh_storage.h"
#include "game/gh_board.h"
#include "game/gh_session.h"
#include "render/gh_d3d11.h"
#include "render/gh_hud.h"
#include "render/gh_scene.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <windowsx.h>

#define GH_REST_Y (GH_BOARD_TOP_Y + GH_MARBLE_RADIUS * 0.86f)

typedef struct GhApp {
    HWND hwnd;
    GhD3D11 d3d;
    GhScene scene;
    GhHud hud;
    GhAudioEngine *audio;
    GhSession session;

    char save_path[MAX_PATH * 3];
    float dpi_scale;
    UINT width;
    UINT height;
    bool running;
    bool minimized;

    /* Drag-to-move helper */
    bool dragging_marble;
    int drag_start_cell;
    float drag_start_x;
    float drag_start_y;
} GhApp;

static void enable_dpi_awareness(void) {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        typedef BOOL(WINAPI *SetDpiCtxFn)(HANDLE);
        SetDpiCtxFn fn = (SetDpiCtxFn)(void *)GetProcAddress(user32, "SetProcessDpiAwarenessContext");
        if (fn) {
            /* DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = (HANDLE)-4 */
            fn((HANDLE)(intptr_t)-4);
            return;
        }
    }
    SetProcessDPIAware();
}

static float get_system_dpi_scale(void) {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        typedef UINT(WINAPI *GetDpiForSysFn)(void);
        GetDpiForSysFn fn = (GetDpiForSysFn)(void *)GetProcAddress(user32, "GetDpiForSystem");
        if (fn) {
            UINT dpi = fn();
            if (dpi >= 96) return (float)dpi / 96.0f;
        }
    }
    HDC dc = GetDC(NULL);
    if (dc) {
        int dpi = GetDeviceCaps(dc, LOGPIXELSX);
        ReleaseDC(NULL, dc);
        if (dpi >= 96) return (float)dpi / 96.0f;
    }
    return 1.0f;
}

static float get_window_dpi_scale(HWND hwnd) {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        typedef UINT(WINAPI *GetDpiForWinFn)(HWND);
        GetDpiForWinFn fn = (GetDpiForWinFn)(void *)GetProcAddress(user32, "GetDpiForWindow");
        if (fn && hwnd) {
            UINT dpi = fn(hwnd);
            if (dpi >= 96) return (float)dpi / 96.0f;
        }
    }
    return 1.0f;
}

static void apply_dark_titlebar(HWND hwnd) {
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;
    typedef HRESULT(WINAPI *DwmSetAttrFn)(HWND, DWORD, LPCVOID, DWORD);
    DwmSetAttrFn fn = (DwmSetAttrFn)(void *)GetProcAddress(dwm, "DwmSetWindowAttribute");
    if (fn) {
        BOOL dark = TRUE;
        /* DWMWA_USE_IMMERSIVE_DARK_MODE = 20 */
        fn(hwnd, 20, &dark, sizeof(dark));
    }
    FreeLibrary(dwm);
}

static void resolve_save_path(char *out, size_t cap) {
    wchar_t appdata[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    if (n > 0 && n < MAX_PATH - 32) {
        wchar_t dir[MAX_PATH];
        _snwprintf(dir, MAX_PATH, L"%ls\\GlassHop", appdata);
        CreateDirectoryW(dir, NULL);
        wchar_t wpath[MAX_PATH];
        _snwprintf(wpath, MAX_PATH, L"%ls\\settings.json", dir);
        int written = WideCharToMultiByte(CP_UTF8, 0, wpath, -1, out, (int)cap, NULL, NULL);
        if (written > 0) return;
    }
    snprintf(out, cap, "glass_hop_settings.json");
}

static void save_profile(const GhApp *app) {
    if (app->save_path[0]) {
        gh_storage_save(app->save_path, &app->session.settings, &app->session.stats);
    }
}

static void sync_audio_settings(GhApp *app) {
    gh_audio_set_sfx(app->audio, app->session.settings.sfx_enabled, app->session.settings.sfx_volume);
    gh_audio_set_bgm(app->audio, app->session.settings.bgm_enabled, app->session.settings.bgm_volume);
}

static void handle_session_events(GhApp *app) {
    GhSession *s = &app->session;
    for (int i = 0; i < s->event_count; ++i) {
        const GhSessionEvent *e = &s->events[i];
        float pan = gh_clampf(e->world_x / 7.5f, -0.75f, 0.75f);
        switch (e->kind) {
            case GH_EVT_SELECT:
                gh_audio_play_sfx(app->audio, GH_SFX_SELECT, pan, 0.92f);
                break;
            case GH_EVT_STEP_LAND:
                gh_audio_play_sfx(app->audio, GH_SFX_STEP_LAND, pan, 0.95f);
                break;
            case GH_EVT_HOP_LAND: {
                int hop_idx = e->hop_index < 0 ? 0 : (e->hop_index > 5 ? 5 : e->hop_index);
                GhSfxId id = (GhSfxId)(GH_SFX_HOP_0 + hop_idx);
                gh_audio_play_sfx(app->audio, id, pan, 1.0f);
                break;
            }
            case GH_EVT_UNDO:
                gh_audio_play_sfx(app->audio, GH_SFX_UNDO, 0.0f, 0.85f);
                break;
            case GH_EVT_HINT:
                gh_audio_play_sfx(app->audio, GH_SFX_HINT, 0.0f, 0.90f);
                break;
            case GH_EVT_WIN:
                gh_audio_play_sfx(app->audio, GH_SFX_WIN, 0.0f, 1.0f);
                save_profile(app);
                break;
            case GH_EVT_LOSE:
                gh_audio_play_sfx(app->audio, GH_SFX_LOSE, 0.0f, 0.92f);
                save_profile(app);
                break;
            default:
                break;
        }
    }
    s->event_count = 0;
}

static void handle_click_board_cell(GhApp *app, int cell) {
    GhSession *s = &app->session;
    if (cell < 0) {
        if (s->selected_cell >= 0) {
            gh_session_clear_selection(s);
            gh_audio_play_sfx(app->audio, GH_SFX_UI_CLICK, 0.0f, 0.55f);
        }
        return;
    }

    if (s->selected_cell >= 0) {
        if (cell == s->selected_cell) {
            gh_session_clear_selection(s);
            gh_audio_play_sfx(app->audio, GH_SFX_UI_CLICK, 0.0f, 0.55f);
            return;
        }
        int midx = gh_session_find_selected_move_to(s, cell);
        if (midx >= 0) {
            int hops = (int)s->selected_moves[midx].path_len - 1;
            bool is_jump = s->selected_moves[midx].is_jump;
            if (gh_session_try_move_to(s, cell)) {
                if (is_jump && hops >= 3) {
                    wchar_t msg[64];
                    swprintf(msg, 64, L"漂亮！连续跳跃 %d 步！", hops);
                    gh_hud_show_toast(&app->hud, msg, 2.4f);
                }
                handle_session_events(app);
                return;
            }
        }
    }

    if (gh_session_select_cell(s, cell)) {
        handle_session_events(app);
    }
}

static void handle_hud_event(GhApp *app, const GhHudEvent *evt) {
    if (!evt || evt->action == GH_HUD_ACT_NONE) return;
    GhSettings ns = app->session.settings;

    switch (evt->action) {
        case GH_HUD_ACT_HINT:
            if (gh_session_request_hint(&app->session)) {
                handle_session_events(app);
                if (app->session.hint_move.is_jump && app->session.hint_move.path_len >= 3) {
                    wchar_t msg[64];
                    swprintf(msg, 64, L"推荐连跳 %d 步，已用青光标出", (int)app->session.hint_move.path_len - 1);
                    gh_hud_show_toast(&app->hud, msg, 2.5f);
                } else {
                    gh_hud_show_toast(&app->hud, L"已为您标出推荐走法", 2.0f);
                }
            }
            break;

        case GH_HUD_ACT_UNDO:
            if (gh_session_undo(&app->session)) {
                handle_session_events(app);
                gh_hud_show_toast(&app->hud, L"已悔回上一步", 1.8f);
            }
            break;

        case GH_HUD_ACT_CAMERA:
            ns.camera_mode = (ns.camera_mode == GH_CAM_TILTED_3D) ? GH_CAM_TOP_DOWN : GH_CAM_TILTED_3D;
            gh_session_apply_settings(&app->session, &ns);
            gh_audio_play_sfx(app->audio, GH_SFX_UI_CLICK, 0.0f, 0.78f);
            gh_hud_show_toast(&app->hud,
                ns.camera_mode == GH_CAM_TOP_DOWN
                    ? L"已切换为纯垂直俯视角" : L"已切换为 3D 桌面俯视角",
                2.0f);
            save_profile(app);
            break;

        case GH_HUD_ACT_TOGGLE_SFX:
            ns.sfx_enabled = !ns.sfx_enabled;
            gh_session_apply_settings(&app->session, &ns);
            sync_audio_settings(app);
            if (ns.sfx_enabled) {
                gh_audio_play_sfx(app->audio, GH_SFX_UI_CLICK, 0.0f, 0.85f);
            }
            save_profile(app);
            break;

        case GH_HUD_ACT_TOGGLE_BGM:
            ns.bgm_enabled = !ns.bgm_enabled;
            gh_session_apply_settings(&app->session, &ns);
            sync_audio_settings(app);
            gh_audio_play_sfx(app->audio, GH_SFX_UI_CLICK, 0.0f, 0.75f);
            save_profile(app);
            break;

        case GH_HUD_ACT_TOGGLE_SETTINGS:
            app->hud.settings_open = !app->hud.settings_open;
            gh_audio_play_sfx(app->audio, GH_SFX_UI_CLICK, 0.25f, 0.78f);
            break;

        case GH_HUD_ACT_NEW_GAME:
            app->hud.settings_open = false;
            app->hud.victory_dismissed = false;
            gh_session_new_game(&app->session);
            gh_audio_play_sfx(app->audio, GH_SFX_SELECT, 0.0f, 0.90f);
            gh_hud_show_toast(&app->hud, L"新局开始，祝您玩得开心！", 2.2f);
            break;

        case GH_HUD_ACT_SET_DIFFICULTY:
            ns.difficulty = (GhDifficulty)evt->int_val;
            gh_session_apply_settings(&app->session, &ns);
            gh_audio_play_sfx(app->audio, GH_SFX_UI_CLICK, 0.25f, 0.75f);
            save_profile(app);
            break;

        case GH_HUD_ACT_SET_LONG_JUMP:
            ns.long_jump = (evt->int_val != 0);
            gh_session_apply_settings(&app->session, &ns);
            gh_audio_play_sfx(app->audio, GH_SFX_UI_CLICK, 0.25f, 0.78f);
            gh_hud_show_toast(&app->hud,
                ns.long_jump ? L"已开启对称远跳规则" : L"已切换为标准隔邻跳规则",
                2.0f);
            save_profile(app);
            break;

        case GH_HUD_ACT_SET_AI_FIRST:
            ns.ai_first = (evt->int_val != 0);
            gh_session_apply_settings(&app->session, &ns);
            gh_audio_play_sfx(app->audio, GH_SFX_UI_CLICK, 0.25f, 0.75f);
            save_profile(app);
            break;

        case GH_HUD_ACT_SET_WOOD:
            ns.wood_theme = (GhWoodTheme)evt->int_val;
            gh_session_apply_settings(&app->session, &ns);
            gh_audio_play_sfx(app->audio, GH_SFX_UI_CLICK, 0.25f, 0.75f);
            save_profile(app);
            break;

        case GH_HUD_ACT_SET_COLOR:
            ns.player_color = (GhMarbleColor)evt->int_val;
            gh_session_apply_settings(&app->session, &ns);
            gh_audio_play_sfx(app->audio, GH_SFX_SELECT, 0.25f, 0.85f);
            save_profile(app);
            break;

        case GH_HUD_ACT_SET_SFX_VOL:
            ns.sfx_volume = gh_clampf(evt->float_val, 0.0f, 1.0f);
            gh_session_apply_settings(&app->session, &ns);
            sync_audio_settings(app);
            save_profile(app);
            break;

        case GH_HUD_ACT_SET_BGM_VOL:
            ns.bgm_volume = gh_clampf(evt->float_val, 0.0f, 1.0f);
            gh_session_apply_settings(&app->session, &ns);
            sync_audio_settings(app);
            save_profile(app);
            break;

        case GH_HUD_ACT_DISMISS_VICTORY:
            app->hud.victory_dismissed = true;
            gh_audio_play_sfx(app->audio, GH_SFX_UI_CLICK, 0.0f, 0.75f);
            break;

        default:
            break;
    }
}

static LRESULT CALLBACK gh_wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    GhApp *app = (GhApp *)(LONG_PTR)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    switch (msg) {
        case WM_NCCREATE: {
            CREATESTRUCTW *cs = (CREATESTRUCTW *)lParam;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
            return TRUE;
        }

        case WM_CLOSE:
            if (app) app->running = false;
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;

        case WM_SIZE:
            if (app) {
                UINT nw = LOWORD(lParam);
                UINT nh = HIWORD(lParam);
                app->minimized = (wParam == SIZE_MINIMIZED || nw == 0 || nh == 0);
                if (!app->minimized && (nw != app->width || nh != app->height)) {
                    app->width = nw;
                    app->height = nh;
                    gh_hud_invalidate_target(&app->hud);
                    gh_d3d11_resize(&app->d3d, nw, nh, app->dpi_scale * 96.0f);
                }
            }
            return 0;

        case WM_DPICHANGED:
            if (app) {
                app->dpi_scale = (float)HIWORD(wParam) / 96.0f;
                RECT *sug = (RECT *)lParam;
                SetWindowPos(hwnd, NULL, sug->left, sug->top,
                             sug->right - sug->left, sug->bottom - sug->top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
                RECT cr;
                GetClientRect(hwnd, &cr);
                UINT nw = (UINT)(cr.right - cr.left);
                UINT nh = (UINT)(cr.bottom - cr.top);
                if (nw >= 16 && nh >= 16) {
                    app->width = nw;
                    app->height = nh;
                    gh_hud_invalidate_target(&app->hud);
                    gh_d3d11_resize(&app->d3d, nw, nh, app->dpi_scale * 96.0f);
                }
            }
            return 0;

        case WM_MOUSEMOVE:
            if (app) {
                float px = (float)GET_X_LPARAM(lParam);
                float py = (float)GET_Y_LPARAM(lParam);
                float lx = px / app->dpi_scale;
                float ly = py / app->dpi_scale;
                GhHudEvent hevt;
                bool over_ui = gh_hud_on_mouse_move(&app->hud, lx, ly, &hevt);
                if (hevt.action != GH_HUD_ACT_NONE) {
                    handle_hud_event(app, &hevt);
                }
                if (over_ui) {
                    gh_session_set_hover_cell(&app->session, -1);
                } else {
                    int cell = gh_scene_pick_cell(&app->scene, &app->session, px, py,
                                                  (float)app->width, (float)app->height);
                    gh_session_set_hover_cell(&app->session, cell);
                }
            }
            return 0;

        case WM_LBUTTONDOWN:
            if (app) {
                SetCapture(hwnd);
                float px = (float)GET_X_LPARAM(lParam);
                float py = (float)GET_Y_LPARAM(lParam);
                float lx = px / app->dpi_scale;
                float ly = py / app->dpi_scale;

                GhHudEvent hevt;
                if (gh_hud_on_mouse_down(&app->hud, lx, ly, &hevt)) {
                    handle_hud_event(app, &hevt);
                    return 0;
                }

                int cell = gh_scene_pick_cell(&app->scene, &app->session, px, py,
                                              (float)app->width, (float)app->height);
                handle_click_board_cell(app, cell);

                if (cell >= 0 && app->session.selected_cell == cell) {
                    app->dragging_marble = true;
                    app->drag_start_cell = cell;
                    app->drag_start_x = px;
                    app->drag_start_y = py;
                }
            }
            return 0;

        case WM_LBUTTONUP:
            if (app) {
                ReleaseCapture();
                gh_hud_on_mouse_up(&app->hud);
                if (app->dragging_marble) {
                    app->dragging_marble = false;
                    float px = (float)GET_X_LPARAM(lParam);
                    float py = (float)GET_Y_LPARAM(lParam);
                    float dist = hypotf(px - app->drag_start_x, py - app->drag_start_y);
                    if (dist > 18.0f * app->dpi_scale) {
                        int cell = gh_scene_pick_cell(&app->scene, &app->session, px, py,
                                                      (float)app->width, (float)app->height);
                        if (cell >= 0 && cell != app->drag_start_cell) {
                            handle_click_board_cell(app, cell);
                        }
                    }
                }
            }
            return 0;

        case WM_RBUTTONDOWN:
            if (app && app->session.selected_cell >= 0) {
                gh_session_clear_selection(&app->session);
                gh_audio_play_sfx(app->audio, GH_SFX_UI_CLICK, 0.0f, 0.55f);
            }
            return 0;

        case WM_KEYDOWN:
            if (app) {
                GhHudEvent hevt = { GH_HUD_ACT_NONE, 0, 0.0f };
                if (wParam == VK_ESCAPE) {
                    if (app->hud.settings_open) {
                        app->hud.settings_open = false;
                        gh_audio_play_sfx(app->audio, GH_SFX_UI_CLICK, 0.0f, 0.65f);
                    } else if (app->session.selected_cell >= 0) {
                        gh_session_clear_selection(&app->session);
                        gh_audio_play_sfx(app->audio, GH_SFX_UI_CLICK, 0.0f, 0.55f);
                    } else {
                        app->hud.settings_open = true;
                        gh_audio_play_sfx(app->audio, GH_SFX_UI_CLICK, 0.25f, 0.70f);
                    }
                } else if (wParam == 'H') {
                    hevt.action = GH_HUD_ACT_HINT;
                } else if (wParam == 'Z' || wParam == 'U') {
                    hevt.action = GH_HUD_ACT_UNDO;
                } else if (wParam == 'V' || wParam == VK_SPACE) {
                    hevt.action = GH_HUD_ACT_CAMERA;
                } else if (wParam == 'M') {
                    hevt.action = GH_HUD_ACT_TOGGLE_SFX;
                } else if (wParam == 'B') {
                    hevt.action = GH_HUD_ACT_TOGGLE_BGM;
                } else if (wParam == 'N') {
                    hevt.action = GH_HUD_ACT_NEW_GAME;
                } else if (wParam == 'S') {
                    hevt.action = GH_HUD_ACT_TOGGLE_SETTINGS;
                }
                if (hevt.action != GH_HUD_ACT_NONE) {
                    handle_hud_event(app, &hevt);
                }
            }
            return 0;

        case WM_SETCURSOR:
            if (app && LOWORD(lParam) == HTCLIENT) {
                bool hand = (app->hud.hovered_btn >= 0) ||
                            (app->session.hovered_cell >= 0 &&
                             gh_session_is_player_interactive(&app->session) &&
                             (app->session.board.cells[app->session.hovered_cell] == GH_SIDE_PLAYER ||
                              app->session.hovered_move_idx >= 0));
                SetCursor(LoadCursorW(NULL, hand ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;

        default:
            break;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int gh_app_run(HINSTANCE hInstance, int nCmdShow) {
    enable_dpi_awareness();
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    GhApp app;
    memset(&app, 0, sizeof(app));
    app.running = true;

    GhSettings settings = gh_settings_default();
    GhStats stats;
    memset(&stats, 0, sizeof(stats));
    resolve_save_path(app.save_path, sizeof(app.save_path));
    gh_storage_load(app.save_path, &settings, &stats);

    gh_session_init(&app.session, &settings, &stats);

    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = gh_wnd_proc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(101));
    wc.hIconSm = wc.hIcon;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpszClassName = L"GlassHopWindowClass";
    RegisterClassExW(&wc);

    RECT work = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int work_w = work.right - work.left;
    int work_h = work.bottom - work.top;
    float sys_dpi = get_system_dpi_scale();
    int target_w = (int)(1240.0f * sys_dpi + 0.5f);
    int target_h = (int)(840.0f * sys_dpi + 0.5f);
    int max_w = work_w - (int)(48.0f * sys_dpi);
    int max_h = work_h - (int)(48.0f * sys_dpi);
    int win_w = (target_w < max_w) ? target_w : max_w;
    int win_h = (target_h < max_h) ? target_h : max_h;
    if (win_w < 840) win_w = work_w < 840 ? work_w : 840;
    if (win_h < 620) win_h = work_h < 620 ? work_h : 620;
    int win_x = work.left + (work_w - win_w) / 2;
    int win_y = work.top + (work_h - win_h) / 2;

    app.hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"琉璃跳棋 · GlassHop",
        WS_OVERLAPPEDWINDOW,
        win_x, win_y, win_w, win_h,
        NULL, NULL, hInstance, &app);
    if (!app.hwnd) {
        gh_session_shutdown(&app.session);
        CoUninitialize();
        return 1;
    }

    apply_dark_titlebar(app.hwnd);
    app.dpi_scale = get_window_dpi_scale(app.hwnd);

    RECT rc;
    GetClientRect(app.hwnd, &rc);
    app.width = (UINT)(rc.right - rc.left);
    app.height = (UINT)(rc.bottom - rc.top);

    if (!gh_d3d11_init_window(&app.d3d, app.hwnd, app.width, app.height, app.dpi_scale * 96.0f) ||
        !gh_scene_init(&app.scene, &app.d3d) ||
        !gh_hud_init(&app.hud, &app.d3d)) {
        MessageBoxW(app.hwnd, L"无法初始化 Direct3D 11 渲染引擎。", L"琉璃跳棋", MB_OK | MB_ICONERROR);
        gh_hud_destroy(&app.hud);
        gh_scene_destroy(&app.scene);
        gh_d3d11_destroy(&app.d3d);
        gh_session_shutdown(&app.session);
        DestroyWindow(app.hwnd);
        CoUninitialize();
        return 1;
    }

    app.audio = gh_audio_create();
    sync_audio_settings(&app);

    gh_scene_update_camera(&app.scene, &app.session.settings, app.width, app.height, 0.0f, true);

    ShowWindow(app.hwnd, nCmdShow);
    UpdateWindow(app.hwnd);

    LARGE_INTEGER freq, prev;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);

    MSG msg;
    while (app.running) {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                app.running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!app.running) break;

        if (app.minimized) {
            Sleep(30);
            QueryPerformanceCounter(&prev);
            continue;
        }

        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        float dt = (float)(now.QuadPart - prev.QuadPart) / (float)freq.QuadPart;
        prev = now;
        if (dt > 0.05f) dt = 0.05f;
        if (dt < 0.0001f) dt = 0.0001f;

        gh_session_update(&app.session, dt);
        handle_session_events(&app);

        gh_scene_update_camera(&app.scene, &app.session.settings, app.width, app.height, dt, false);
        gh_hud_update(&app.hud, &app.session, dt);

        gh_d3d11_begin_3d(&app.d3d, 0.09f, 0.06f, 0.045f);
        gh_scene_render(&app.scene, &app.d3d, &app.session);
        if (gh_d3d11_begin_2d(&app.d3d)) {
            gh_hud_render(&app.hud, &app.d3d, &app.scene, &app.session, app.dpi_scale);
            gh_d3d11_end_and_present(&app.d3d, true);
        }
    }

    save_profile(&app);
    gh_audio_destroy(app.audio);
    gh_hud_destroy(&app.hud);
    gh_scene_destroy(&app.scene);
    gh_d3d11_destroy(&app.d3d);
    gh_session_shutdown(&app.session);
    CoUninitialize();
    return 0;
}

/* ---- Headless Offscreen Screenshot Renderer (Visual Verification & Showcase) ---- */

static void apply_demo_move(GhSession *s, int from, int to) {
    GhMove moves[GH_MAX_CELL_MOVES];
    int n = gh_rules_gen_moves_for_cell(&s->board, from, s->settings.long_jump, moves, GH_MAX_CELL_MOVES);
    for (int i = 0; i < n; ++i) {
        if (moves[i].to == to) {
            int mv_idx = s->cell_to_marble[from];
            gh_rules_apply_move(&s->board, &moves[i]);
            if (mv_idx >= 0) {
                GhMarbleVisual *mv = &s->marbles[mv_idx];
                for (int p = 0; p < (int)moves[i].path_len - 1; ++p) {
                    const GhCellInfo *c0 = gh_board_cell(moves[i].path[p]);
                    const GhCellInfo *c1 = gh_board_cell(moves[i].path[p + 1]);
                    GhVec3 disp = gh_v3(c1->x - c0->x, 0.0f, c1->z - c0->z);
                    GhQuat dq = gh_quat_roll_delta(disp, GH_MARBLE_RADIUS);
                    mv->orient = gh_quat_norm(gh_quat_mul(dq, mv->orient));
                }
                const GhCellInfo *dst = gh_board_cell(to);
                s->cell_to_marble[from] = -1;
                s->cell_to_marble[to] = (int8_t)mv_idx;
                mv->cell = to;
                mv->pos = gh_v3(dst->x, GH_REST_Y, dst->z);
            }
            s->last_move = moves[i];
            s->last_move_valid = true;
            s->last_move_age = 1.2f;
            s->last_move_side = s->board.cells[to];
            return;
        }
    }
}

static void setup_showcase_midgame(GhSession *s) {
    memset(s->board.cells, GH_SIDE_NONE, sizeof(s->board.cells));
    memset(s->cell_to_marble, -1, sizeof(s->cell_to_marble));

    int p_coords[10][2] = {
        { 0,  4},
        {-1,  3},
        { 0,  1},
        { 4, -8},
        { 3, -7},
        {-1,  5},
        { 1,  2},
        {-2,  2},
        { 2, -2},
        { 1, -4}
    };
    int a_coords[10][2] = {
        { 0, -1},
        { 2, -5},
        {-3,  7},
        { 1, -5},
        { 2, -4},
        {-1, -2},
        { 1,  0},
        {-1,  1},
        { 2,  1},
        {-2,  4}
    };

    for (int i = 0; i < 10; ++i) {
        int pc = gh_board_find_qr(p_coords[i][0], p_coords[i][1]);
        int ac = gh_board_find_qr(a_coords[i][0], a_coords[i][1]);
        s->board.cells[pc] = GH_SIDE_PLAYER;
        s->board.cells[ac] = GH_SIDE_AI;
        s->cell_to_marble[pc] = (int8_t)i;
        s->cell_to_marble[ac] = (int8_t)(10 + i);

        const GhCellInfo *pci = gh_board_cell(pc);
        const GhCellInfo *aci = gh_board_cell(ac);

        s->marbles[i].side = GH_SIDE_PLAYER;
        s->marbles[i].cell = pc;
        s->marbles[i].pos = gh_v3(pci->x, GH_REST_Y, pci->z);
        GhVec3 disp_p = gh_v3((float)(i % 3 - 1) * 1.15f, 0.0f, -1.8f - (float)i * 0.45f);
        s->marbles[i].orient = gh_quat_norm(gh_quat_mul(gh_quat_roll_delta(disp_p, GH_MARBLE_RADIUS), s->marbles[i].orient));

        s->marbles[10 + i].side = GH_SIDE_AI;
        s->marbles[10 + i].cell = ac;
        s->marbles[10 + i].pos = gh_v3(aci->x, GH_REST_Y, aci->z);
        GhVec3 disp_a = gh_v3((float)((i + 1) % 3 - 1) * 1.1f, 0.0f, 1.5f + (float)i * 0.42f);
        s->marbles[10 + i].orient = gh_quat_norm(gh_quat_mul(gh_quat_roll_delta(disp_a, GH_MARBLE_RADIUS), s->marbles[10 + i].orient));
    }

    s->turn_count = 11;
    s->turn = GH_SIDE_PLAYER;

    int best_cell = -1;
    int best_hops = 0;
    int best_dest = -1;
    for (int i = 0; i < 10; ++i) {
        int c = s->marbles[i].cell;
        GhMove ml[GH_MAX_CELL_MOVES];
        int n = gh_rules_gen_moves_for_cell(&s->board, c, false, ml, GH_MAX_CELL_MOVES);
        for (int m = 0; m < n; ++m) {
            int hops = (int)ml[m].path_len - 1;
            if (ml[m].is_jump && hops > best_hops) {
                best_hops = hops;
                best_cell = c;
                best_dest = ml[m].to;
            }
        }
    }
    if (best_cell >= 0) {
        gh_session_select_cell(s, best_cell);
        gh_session_set_hover_cell(s, best_dest);
        for (int f = 0; f < 30; ++f) gh_session_update(s, 0.016f);
    }
}

int gh_app_render_screenshot(const wchar_t *scene_name, const wchar_t *out_path, UINT width, UINT height) {
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    GhD3D11 d3d;
    GhScene scene;
    GhHud hud;
    GhSession session;

    GhSettings settings = gh_settings_default();
    GhStats stats;
    memset(&stats, 0, sizeof(stats));
    stats.games_played = 12;
    stats.games_won = 9;
    stats.best_win_turns = 28;
    stats.longest_chain_hops = 5;

    gh_session_init(&session, &settings, &stats);

    float test_dpi_scale = (wcscmp(scene_name, L"hidpi") == 0) ? 1.5f : 1.0f;

    if (!gh_d3d11_init_offscreen(&d3d, width, height, 96.0f * test_dpi_scale) ||
        !gh_scene_init(&scene, &d3d) ||
        !gh_hud_init(&hud, &d3d)) {
        gh_hud_destroy(&hud);
        gh_scene_destroy(&scene);
        gh_d3d11_destroy(&d3d);
        gh_session_shutdown(&session);
        CoUninitialize();
        return 1;
    }

    if (wcscmp(scene_name, L"selected") == 0) {
        setup_showcase_midgame(&session);
        scene.time = 1.4f;
    } else if (wcscmp(scene_name, L"topdown") == 0) {
        session.settings.camera_mode = GH_CAM_TOP_DOWN;
        session.settings.wood_theme = GH_WOOD_MAPLE;
        session.settings.player_color = GH_COLOR_EMERALD;
        setup_showcase_midgame(&session);
        scene.time = 2.1f;
    } else if (wcscmp(scene_name, L"settings") == 0) {
        hud.settings_open = true;
        hud.settings_anim = 1.0f;
        int f1 = gh_board_find_qr(-2, 5);
        int t1 = gh_board_find_qr(-2, 4);
        apply_demo_move(&session, f1, t1);
        scene.time = 0.9f;
    } else if (wcscmp(scene_name, L"victory") == 0) {
        memset(session.board.cells, GH_SIDE_NONE, sizeof(session.board.cells));
        memset(session.cell_to_marble, -1, sizeof(session.cell_to_marble));
        int pi = 0, ai = 0;
        for (int c = 0; c < GH_BOARD_CELLS; ++c) {
            if (gh_board_cell(c)->camp == GH_CAMP_NORTH && pi < 10) {
                session.board.cells[c] = GH_SIDE_PLAYER;
                session.cell_to_marble[c] = (int8_t)pi;
                session.marbles[pi].cell = c;
                session.marbles[pi].pos = gh_v3(gh_board_cell(c)->x, GH_REST_Y, gh_board_cell(c)->z);
                GhVec3 d = gh_v3((float)(pi % 3 - 1) * 1.4f, 0.0f, -2.5f - (float)pi * 0.5f);
                session.marbles[pi].orient = gh_quat_norm(gh_quat_mul(gh_quat_roll_delta(d, GH_MARBLE_RADIUS), session.marbles[pi].orient));
                pi++;
            } else if (gh_board_cell(c)->camp == GH_CAMP_SOUTH && ai < 8) {
                session.board.cells[c] = GH_SIDE_AI;
                session.cell_to_marble[c] = (int8_t)(10 + ai);
                session.marbles[10 + ai].cell = c;
                session.marbles[10 + ai].pos = gh_v3(gh_board_cell(c)->x, GH_REST_Y, gh_board_cell(c)->z);
                ai++;
            }
        }
        int rem[2] = { gh_board_find_qr(-1, 3), gh_board_find_qr(0, 2) };
        for (int k = 0; k < 2; ++k) {
            session.board.cells[rem[k]] = GH_SIDE_AI;
            session.cell_to_marble[rem[k]] = (int8_t)(10 + ai);
            session.marbles[10 + ai].cell = rem[k];
            session.marbles[10 + ai].pos = gh_v3(gh_board_cell(rem[k])->x, GH_REST_Y, gh_board_cell(rem[k])->z);
            ai++;
        }
        session.winner = GH_SIDE_PLAYER;
        session.turn_count = 29;
        session.victory_time = 1.6f;
        scene.time = 1.6f;
    } else if (wcscmp(scene_name, L"hidpi") == 0) {
        hud.settings_open = true;
        hud.settings_anim = 1.0f;
        setup_showcase_midgame(&session);
        scene.time = 1.2f;
    } else {
        scene.time = 0.5f;
    }

    gh_scene_update_camera(&scene, &session.settings, width, height, 0.0f, true);
    gh_d3d11_begin_3d(&d3d, 0.09f, 0.06f, 0.045f);
    gh_scene_render(&scene, &d3d, &session);
    if (gh_d3d11_begin_2d(&d3d)) {
        gh_hud_render(&hud, &d3d, &scene, &session, test_dpi_scale);
        gh_d3d11_end_and_present(&d3d, false);
    }

    bool ok = gh_d3d11_save_png(&d3d, out_path);

    gh_hud_destroy(&hud);
    gh_scene_destroy(&scene);
    gh_d3d11_destroy(&d3d);
    gh_session_shutdown(&session);
    CoUninitialize();
    return ok ? 0 : 2;
}
