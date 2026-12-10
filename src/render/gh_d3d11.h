#ifndef GH_D3D11_H
#define GH_D3D11_H

#include "render/gh_d2d_shim.h"

#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct GhD3D11 {
    ID3D11Device *device;
    ID3D11DeviceContext *ctx;
    IDXGISwapChain *swap_chain; /* NULL in pure offscreen screenshot mode */

    /* Back buffer (either swap chain buffer 0 or offscreen texture) */
    ID3D11Texture2D *back_tex;
    ID3D11RenderTargetView *back_rtv;

    /* 4x MSAA scene render target + depth buffer (resolved to back_tex before D2D overlay) */
    ID3D11Texture2D *msaa_color;
    ID3D11RenderTargetView *msaa_rtv;
    ID3D11Texture2D *msaa_depth;
    ID3D11DepthStencilView *msaa_dsv;
    UINT msaa_samples;

    /* Direct2D 1.0 + DirectWrite overlay directly on back_tex DXGI surface */
    GH_ID2D1Factory *d2d_factory;
    GH_ID2D1RenderTarget *d2d_rt;
    GH_IDWriteFactory *dwrite_factory;

    UINT width;
    UINT height;
    float dpi;
    bool is_warp;
    bool offscreen;
} GhD3D11;

/* Initialize for a real Win32 HWND (windowed presentation) */
bool gh_d3d11_init_window(GhD3D11 *r, HWND hwnd, UINT width, UINT height, float dpi);

/* Initialize headless offscreen render target (for --screenshot verification) */
bool gh_d3d11_init_offscreen(GhD3D11 *r, UINT width, UINT height, float dpi);

bool gh_d3d11_resize(GhD3D11 *r, UINT width, UINT height, float dpi);
void gh_d3d11_destroy(GhD3D11 *r);

/* Frame phases:
 *   1. gh_d3d11_begin_3d() -> draw 3D scene into MSAA target
 *   2. gh_d3d11_resolve_to_2d() -> resolve MSAA into back_tex & BeginDraw D2D
 *   3. gh_d3d11_end_and_present() -> EndDraw D2D & Present (if windowed)
 */
void gh_d3d11_begin_3d(GhD3D11 *r, float clear_r, float clear_g, float clear_b);
bool gh_d3d11_begin_2d(GhD3D11 *r);
void gh_d3d11_end_and_present(GhD3D11 *r, bool vsync);

/* Save current back_tex to a PNG file via Windows Imaging Component (WIC). */
bool gh_d3d11_save_png(GhD3D11 *r, const wchar_t *file_path);

#endif /* GH_D3D11_H */
