#define COBJMACROS
#define CINTERFACE

#include "render/gh_d3d11.h"

#include <wincodec.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const IID GH_IID_IDXGISurface = {
    0xcafcb56c, 0x6ac3, 0x4889, { 0xbf, 0x47, 0x9e, 0x23, 0xbb, 0xd2, 0x60, 0xec }
};
static const IID GH_IID_ID3D11Texture2D = {
    0x6f15aaf2, 0xd208, 0x4e89, { 0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c }
};

static void release_size_dependent(GhD3D11 *r) {
    if (r->ctx) {
        ID3D11DeviceContext_OMSetRenderTargets(r->ctx, 0, NULL, NULL);
        ID3D11DeviceContext_Flush(r->ctx);
    }
    GH_SAFE_RELEASE(r->d2d_rt);
    if (r->msaa_dsv)   { ID3D11DepthStencilView_Release(r->msaa_dsv); r->msaa_dsv = NULL; }
    if (r->msaa_depth) { ID3D11Texture2D_Release(r->msaa_depth); r->msaa_depth = NULL; }
    if (r->msaa_rtv)   { ID3D11RenderTargetView_Release(r->msaa_rtv); r->msaa_rtv = NULL; }
    if (r->msaa_color) { ID3D11Texture2D_Release(r->msaa_color); r->msaa_color = NULL; }
    if (r->back_rtv)   { ID3D11RenderTargetView_Release(r->back_rtv); r->back_rtv = NULL; }
    if (r->back_tex)   { ID3D11Texture2D_Release(r->back_tex); r->back_tex = NULL; }
}

static bool create_size_dependent(GhD3D11 *r, UINT width, UINT height, float dpi) {
    if (width < 16) width = 16;
    if (height < 16) height = 16;
    r->width = width;
    r->height = height;
    r->dpi = dpi > 10.0f ? dpi : 96.0f;

    HRESULT hr;
    if (r->offscreen) {
        D3D11_TEXTURE2D_DESC td;
        memset(&td, 0, sizeof(td));
        td.Width = width;
        td.Height = height;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        hr = ID3D11Device_CreateTexture2D(r->device, &td, NULL, &r->back_tex);
        if (FAILED(hr)) return false;
    } else {
        hr = IDXGISwapChain_GetBuffer(r->swap_chain, 0, &GH_IID_ID3D11Texture2D, (void **)&r->back_tex);
        if (FAILED(hr)) return false;
    }

    hr = ID3D11Device_CreateRenderTargetView(r->device, (ID3D11Resource *)r->back_tex, NULL, &r->back_rtv);
    if (FAILED(hr)) return false;

    /* Pick best MSAA count (4x preferred) */
    UINT q = 0;
    r->msaa_samples = 1;
    if (SUCCEEDED(ID3D11Device_CheckMultisampleQualityLevels(r->device, DXGI_FORMAT_B8G8R8A8_UNORM, 4, &q)) && q > 0) {
        r->msaa_samples = 4;
    }

    D3D11_TEXTURE2D_DESC md;
    memset(&md, 0, sizeof(md));
    md.Width = width;
    md.Height = height;
    md.MipLevels = 1;
    md.ArraySize = 1;
    md.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    md.SampleDesc.Count = r->msaa_samples;
    md.SampleDesc.Quality = 0;
    md.Usage = D3D11_USAGE_DEFAULT;
    md.BindFlags = D3D11_BIND_RENDER_TARGET;
    hr = ID3D11Device_CreateTexture2D(r->device, &md, NULL, &r->msaa_color);
    if (FAILED(hr)) return false;

    hr = ID3D11Device_CreateRenderTargetView(r->device, (ID3D11Resource *)r->msaa_color, NULL, &r->msaa_rtv);
    if (FAILED(hr)) return false;

    D3D11_TEXTURE2D_DESC dd;
    memset(&dd, 0, sizeof(dd));
    dd.Width = width;
    dd.Height = height;
    dd.MipLevels = 1;
    dd.ArraySize = 1;
    dd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dd.SampleDesc.Count = r->msaa_samples;
    dd.SampleDesc.Quality = 0;
    dd.Usage = D3D11_USAGE_DEFAULT;
    dd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    hr = ID3D11Device_CreateTexture2D(r->device, &dd, NULL, &r->msaa_depth);
    if (FAILED(hr)) return false;

    hr = ID3D11Device_CreateDepthStencilView(r->device, (ID3D11Resource *)r->msaa_depth, NULL, &r->msaa_dsv);
    if (FAILED(hr)) return false;

    /* Create D2D1 render target sharing the DXGI surface of back_tex */
    IDXGISurface *surf = NULL;
    hr = ID3D11Texture2D_QueryInterface(r->back_tex, &GH_IID_IDXGISurface, (void **)&surf);
    if (SUCCEEDED(hr) && surf) {
        D2D1_RENDER_TARGET_PROPERTIES props;
        memset(&props, 0, sizeof(props));
        props.type = D2D1_RENDER_TARGET_TYPE_DEFAULT;
        props.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
        props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
        props.dpiX = r->dpi;
        props.dpiY = r->dpi;
        hr = r->d2d_factory->lpVtbl->CreateDxgiSurfaceRenderTarget(r->d2d_factory, surf, &props, &r->d2d_rt);
        IDXGISurface_Release(surf);
        if (SUCCEEDED(hr) && r->d2d_rt) {
            r->d2d_rt->lpVtbl->SetAntialiasMode(r->d2d_rt, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            r->d2d_rt->lpVtbl->SetTextAntialiasMode(r->d2d_rt, D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        }
    }

    return r->d2d_rt != NULL;
}

static bool init_d2d_and_dwrite(GhD3D11 *r) {
    D2D1_FACTORY_OPTIONS opts;
    memset(&opts, 0, sizeof(opts));
    HRESULT hr = D2D1CreateFactory(
        D2D1_FACTORY_TYPE_SINGLE_THREADED,
        &GH_IID_ID2D1Factory,
        &opts,
        (void **)&r->d2d_factory);
    if (FAILED(hr) || !r->d2d_factory) return false;

    hr = DWriteCreateFactory(
        GH_DWRITE_FACTORY_TYPE_SHARED,
        &GH_IID_IDWriteFactory,
        (void **)&r->dwrite_factory);
    return SUCCEEDED(hr) && r->dwrite_factory != NULL;
}

bool gh_d3d11_init_window(GhD3D11 *r, HWND hwnd, UINT width, UINT height, float dpi) {
    memset(r, 0, sizeof(*r));
    r->offscreen = false;

    if (!init_d2d_and_dwrite(r)) return false;

    DXGI_SWAP_CHAIN_DESC sd;
    memset(&sd, 0, sizeof(sd));
    sd.BufferCount = 2;
    sd.BufferDesc.Width = width > 16 ? width : 16;
    sd.BufferDesc.Height = height > 16 ? height : 16;
    sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
    D3D_FEATURE_LEVEL chosen = D3D_FEATURE_LEVEL_10_0;

    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, flags,
        levels, 3, D3D11_SDK_VERSION,
        &sd, &r->swap_chain, &r->device, &chosen, &r->ctx);
    if (FAILED(hr)) {
        r->is_warp = true;
        hr = D3D11CreateDeviceAndSwapChain(
            NULL, D3D_DRIVER_TYPE_WARP, NULL, flags,
            levels, 3, D3D11_SDK_VERSION,
            &sd, &r->swap_chain, &r->device, &chosen, &r->ctx);
    }
    if (FAILED(hr) || !r->device || !r->swap_chain) {
        gh_d3d11_destroy(r);
        return false;
    }

    if (!create_size_dependent(r, sd.BufferDesc.Width, sd.BufferDesc.Height, dpi)) {
        gh_d3d11_destroy(r);
        return false;
    }
    return true;
}

bool gh_d3d11_init_offscreen(GhD3D11 *r, UINT width, UINT height, float dpi) {
    memset(r, 0, sizeof(*r));
    r->offscreen = true;

    if (!init_d2d_and_dwrite(r)) return false;

    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
    D3D_FEATURE_LEVEL chosen = D3D_FEATURE_LEVEL_10_0;

    HRESULT hr = D3D11CreateDevice(
        NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, flags,
        levels, 3, D3D11_SDK_VERSION,
        &r->device, &chosen, &r->ctx);
    if (FAILED(hr)) {
        r->is_warp = true;
        hr = D3D11CreateDevice(
            NULL, D3D_DRIVER_TYPE_WARP, NULL, flags,
            levels, 3, D3D11_SDK_VERSION,
            &r->device, &chosen, &r->ctx);
    }
    if (FAILED(hr) || !r->device) {
        gh_d3d11_destroy(r);
        return false;
    }

    if (!create_size_dependent(r, width, height, dpi)) {
        gh_d3d11_destroy(r);
        return false;
    }
    return true;
}

bool gh_d3d11_resize(GhD3D11 *r, UINT width, UINT height, float dpi) {
    if (!r->device || width < 16 || height < 16) return false;
    release_size_dependent(r);
    if (!r->offscreen && r->swap_chain) {
        HRESULT hr = IDXGISwapChain_ResizeBuffers(
            r->swap_chain, 0, width, height, DXGI_FORMAT_B8G8R8A8_UNORM, 0);
        if (FAILED(hr)) return false;
    }
    return create_size_dependent(r, width, height, dpi);
}

void gh_d3d11_destroy(GhD3D11 *r) {
    release_size_dependent(r);
    GH_SAFE_RELEASE(r->dwrite_factory);
    GH_SAFE_RELEASE(r->d2d_factory);
    if (r->swap_chain) { IDXGISwapChain_Release(r->swap_chain); r->swap_chain = NULL; }
    if (r->ctx)        { ID3D11DeviceContext_Release(r->ctx); r->ctx = NULL; }
    if (r->device)     { ID3D11Device_Release(r->device); r->device = NULL; }
}

void gh_d3d11_begin_3d(GhD3D11 *r, float clear_r, float clear_g, float clear_b) {
    D3D11_VIEWPORT vp;
    vp.TopLeftX = 0.0f;
    vp.TopLeftY = 0.0f;
    vp.Width = (float)r->width;
    vp.Height = (float)r->height;
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    ID3D11DeviceContext_RSSetViewports(r->ctx, 1, &vp);
    ID3D11DeviceContext_OMSetRenderTargets(r->ctx, 1, &r->msaa_rtv, r->msaa_dsv);

    float cc[4] = { clear_r, clear_g, clear_b, 1.0f };
    ID3D11DeviceContext_ClearRenderTargetView(r->ctx, r->msaa_rtv, cc);
    ID3D11DeviceContext_ClearDepthStencilView(r->ctx, r->msaa_dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
}

bool gh_d3d11_begin_2d(GhD3D11 *r) {
    /* Resolve MSAA 3D scene onto swapchain/offscreen back buffer */
    ID3D11DeviceContext_OMSetRenderTargets(r->ctx, 0, NULL, NULL);
    if (r->msaa_samples > 1) {
        ID3D11DeviceContext_ResolveSubresource(
            r->ctx,
            (ID3D11Resource *)r->back_tex, 0,
            (ID3D11Resource *)r->msaa_color, 0,
            DXGI_FORMAT_B8G8R8A8_UNORM);
    } else {
        ID3D11DeviceContext_CopyResource(
            r->ctx,
            (ID3D11Resource *)r->back_tex,
            (ID3D11Resource *)r->msaa_color);
    }

    if (!r->d2d_rt) return false;
    r->d2d_rt->lpVtbl->BeginDraw(r->d2d_rt);
    return true;
}

void gh_d3d11_end_and_present(GhD3D11 *r, bool vsync) {
    if (r->d2d_rt) {
        r->d2d_rt->lpVtbl->EndDraw(r->d2d_rt, NULL, NULL);
    }
    if (!r->offscreen && r->swap_chain) {
        IDXGISwapChain_Present(r->swap_chain, vsync ? 1 : 0, 0);
    } else if (r->ctx) {
        ID3D11DeviceContext_Flush(r->ctx);
    }
}

bool gh_d3d11_save_png(GhD3D11 *r, const wchar_t *file_path) {
    if (!r->device || !r->ctx || !r->back_tex || !file_path) return false;

    D3D11_TEXTURE2D_DESC sd;
    memset(&sd, 0, sizeof(sd));
    sd.Width = r->width;
    sd.Height = r->height;
    sd.MipLevels = 1;
    sd.ArraySize = 1;
    sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.Usage = D3D11_USAGE_STAGING;
    sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

    ID3D11Texture2D *staging = NULL;
    if (FAILED(ID3D11Device_CreateTexture2D(r->device, &sd, NULL, &staging)) || !staging) {
        return false;
    }

    ID3D11DeviceContext_CopyResource(r->ctx, (ID3D11Resource *)staging, (ID3D11Resource *)r->back_tex);

    D3D11_MAPPED_SUBRESOURCE mapped;
    memset(&mapped, 0, sizeof(mapped));
    if (FAILED(ID3D11DeviceContext_Map(r->ctx, (ID3D11Resource *)staging, 0, D3D11_MAP_READ, 0, &mapped))) {
        ID3D11Texture2D_Release(staging);
        return false;
    }

    bool ok = false;
    IWICImagingFactory *wic = NULL;
    IWICStream *stream = NULL;
    IWICBitmapEncoder *encoder = NULL;
    IWICBitmapFrameEncode *frame = NULL;

    if (SUCCEEDED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                                   &IID_IWICImagingFactory, (void **)&wic)) && wic) {
        if (SUCCEEDED(IWICImagingFactory_CreateStream(wic, &stream)) &&
            SUCCEEDED(IWICStream_InitializeFromFilename(stream, file_path, GENERIC_WRITE)) &&
            SUCCEEDED(IWICImagingFactory_CreateEncoder(wic, &GUID_ContainerFormatPng, NULL, &encoder)) &&
            SUCCEEDED(IWICBitmapEncoder_Initialize(encoder, (IStream *)stream, WICBitmapEncoderNoCache)) &&
            SUCCEEDED(IWICBitmapEncoder_CreateNewFrame(encoder, &frame, NULL)) &&
            SUCCEEDED(IWICBitmapFrameEncode_Initialize(frame, NULL)) &&
            SUCCEEDED(IWICBitmapFrameEncode_SetSize(frame, r->width, r->height))) {
            WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGRA;
            if (SUCCEEDED(IWICBitmapFrameEncode_SetPixelFormat(frame, &pf))) {
                UINT stride = r->width * 4;
                BYTE *buf = (BYTE *)malloc((size_t)stride * r->height);
                if (buf) {
                    const BYTE *src = (const BYTE *)mapped.pData;
                    for (UINT y = 0; y < r->height; ++y) {
                        BYTE *dst_row = buf + (size_t)y * stride;
                        const BYTE *src_row = src + (size_t)y * mapped.RowPitch;
                        for (UINT x = 0; x < r->width; ++x) {
                            dst_row[x * 4 + 0] = src_row[x * 4 + 0];
                            dst_row[x * 4 + 1] = src_row[x * 4 + 1];
                            dst_row[x * 4 + 2] = src_row[x * 4 + 2];
                            dst_row[x * 4 + 3] = 255;
                        }
                    }
                    if (SUCCEEDED(IWICBitmapFrameEncode_WritePixels(frame, r->height, stride, stride * r->height, buf)) &&
                        SUCCEEDED(IWICBitmapFrameEncode_Commit(frame)) &&
                        SUCCEEDED(IWICBitmapEncoder_Commit(encoder))) {
                        ok = true;
                    }
                    free(buf);
                }
            }
        }
    }

    if (frame)   IWICBitmapFrameEncode_Release(frame);
    if (encoder) IWICBitmapEncoder_Release(encoder);
    if (stream)  IWICStream_Release(stream);
    if (wic)     IWICImagingFactory_Release(wic);

    ID3D11DeviceContext_Unmap(r->ctx, (ID3D11Resource *)staging, 0);
    ID3D11Texture2D_Release(staging);
    return ok;
}
