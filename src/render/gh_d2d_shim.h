#ifndef GH_D2D_SHIM_H
#define GH_D2D_SHIM_H

/*
 * Pure C17 COM vtable shim for Direct2D 1.0 and DirectWrite.
 * Works identically on MinGW-w64 (-std=c17) and MSVC (/std:c17) without
 * requiring C++ headers (<dwrite.h> cannot be parsed in MSVC C mode).
 */

#include <windows.h>
#include <d2d1.h>

#ifdef __cplusplus
extern "C" {
#endif

/* DirectWrite core enums & structs (matching Windows SDK / MinGW ABI) */
typedef enum GH_DWRITE_FACTORY_TYPE {
    GH_DWRITE_FACTORY_TYPE_SHARED = 0,
    GH_DWRITE_FACTORY_TYPE_ISOLATED = 1
} GH_DWRITE_FACTORY_TYPE;

typedef enum GH_DWRITE_FONT_WEIGHT {
    GH_DWRITE_FONT_WEIGHT_LIGHT = 300,
    GH_DWRITE_FONT_WEIGHT_NORMAL = 400,
    GH_DWRITE_FONT_WEIGHT_MEDIUM = 500,
    GH_DWRITE_FONT_WEIGHT_SEMI_BOLD = 600,
    GH_DWRITE_FONT_WEIGHT_BOLD = 700
} GH_DWRITE_FONT_WEIGHT;

typedef enum GH_DWRITE_FONT_STYLE {
    GH_DWRITE_FONT_STYLE_NORMAL = 0,
    GH_DWRITE_FONT_STYLE_OBLIQUE = 1,
    GH_DWRITE_FONT_STYLE_ITALIC = 2
} GH_DWRITE_FONT_STYLE;

typedef enum GH_DWRITE_FONT_STRETCH {
    GH_DWRITE_FONT_STRETCH_NORMAL = 5
} GH_DWRITE_FONT_STRETCH;

typedef enum GH_DWRITE_TEXT_ALIGNMENT {
    GH_DWRITE_TEXT_ALIGNMENT_LEADING = 0,
    GH_DWRITE_TEXT_ALIGNMENT_TRAILING = 1,
    GH_DWRITE_TEXT_ALIGNMENT_CENTER = 2
} GH_DWRITE_TEXT_ALIGNMENT;

typedef enum GH_DWRITE_PARAGRAPH_ALIGNMENT {
    GH_DWRITE_PARAGRAPH_ALIGNMENT_NEAR = 0,
    GH_DWRITE_PARAGRAPH_ALIGNMENT_FAR = 1,
    GH_DWRITE_PARAGRAPH_ALIGNMENT_CENTER = 2
} GH_DWRITE_PARAGRAPH_ALIGNMENT;

typedef enum GH_DWRITE_WORD_WRAPPING {
    GH_DWRITE_WORD_WRAPPING_WRAP = 0,
    GH_DWRITE_WORD_WRAPPING_NO_WRAP = 1
} GH_DWRITE_WORD_WRAPPING;

typedef struct GH_ID2D1Factory GH_ID2D1Factory;
typedef struct GH_ID2D1FactoryVtbl GH_ID2D1FactoryVtbl;
typedef struct GH_ID2D1RenderTarget GH_ID2D1RenderTarget;
typedef struct GH_ID2D1RenderTargetVtbl GH_ID2D1RenderTargetVtbl;
typedef struct GH_ID2D1Brush GH_ID2D1Brush;
typedef struct GH_ID2D1BrushVtbl GH_ID2D1BrushVtbl;
typedef struct GH_ID2D1SolidColorBrush GH_ID2D1SolidColorBrush;
typedef struct GH_ID2D1SolidColorBrushVtbl GH_ID2D1SolidColorBrushVtbl;
typedef struct GH_ID2D1GradientStopCollection GH_ID2D1GradientStopCollection;
typedef struct GH_ID2D1LinearGradientBrush GH_ID2D1LinearGradientBrush;
typedef struct GH_ID2D1LinearGradientBrushVtbl GH_ID2D1LinearGradientBrushVtbl;
typedef struct GH_IDWriteFactory GH_IDWriteFactory;
typedef struct GH_IDWriteFactoryVtbl GH_IDWriteFactoryVtbl;
typedef struct GH_IDWriteTextFormat GH_IDWriteTextFormat;
typedef struct GH_IDWriteTextFormatVtbl GH_IDWriteTextFormatVtbl;

struct GH_ID2D1Factory { const GH_ID2D1FactoryVtbl *lpVtbl; };
struct GH_ID2D1RenderTarget { const GH_ID2D1RenderTargetVtbl *lpVtbl; };
struct GH_ID2D1Brush { const GH_ID2D1BrushVtbl *lpVtbl; };
struct GH_ID2D1SolidColorBrush { const GH_ID2D1SolidColorBrushVtbl *lpVtbl; };
struct GH_ID2D1GradientStopCollection { const void *lpVtbl; };
struct GH_ID2D1LinearGradientBrush { const GH_ID2D1LinearGradientBrushVtbl *lpVtbl; };
struct GH_IDWriteFactory { const GH_IDWriteFactoryVtbl *lpVtbl; };
struct GH_IDWriteTextFormat { const GH_IDWriteTextFormatVtbl *lpVtbl; };

struct GH_ID2D1FactoryVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *This, REFIID riid, void **ppvObject);
    ULONG (STDMETHODCALLTYPE *AddRef)(void *This);
    ULONG (STDMETHODCALLTYPE *Release)(void *This);
    HRESULT (STDMETHODCALLTYPE *ReloadSystemMetrics)(GH_ID2D1Factory *This);
    void (STDMETHODCALLTYPE *GetDesktopDpi)(GH_ID2D1Factory *This, FLOAT *dpiX, FLOAT *dpiY);
    void *CreateRectangleGeometry;
    void *CreateRoundedRectangleGeometry;
    void *CreateEllipseGeometry;
    void *CreateGeometryGroup;
    void *CreateTransformedGeometry;
    void *CreatePathGeometry;
    void *CreateStrokeStyle;
    void *CreateDrawingStateBlock;
    void *CreateWicBitmapRenderTarget;
    void *CreateHwndRenderTarget;
    HRESULT (STDMETHODCALLTYPE *CreateDxgiSurfaceRenderTarget)(
        GH_ID2D1Factory *This,
        void *dxgiSurface,
        const D2D1_RENDER_TARGET_PROPERTIES *renderTargetProperties,
        GH_ID2D1RenderTarget **renderTarget);
    void *CreateDCRenderTarget;
};

struct GH_ID2D1RenderTargetVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *This, REFIID riid, void **ppvObject);
    ULONG (STDMETHODCALLTYPE *AddRef)(void *This);
    ULONG (STDMETHODCALLTYPE *Release)(void *This);
    void *GetFactory;
    void *CreateBitmap;
    void *CreateBitmapFromWicBitmap;
    void *CreateSharedBitmap;
    void *CreateBitmapBrush;
    HRESULT (STDMETHODCALLTYPE *CreateSolidColorBrush)(
        GH_ID2D1RenderTarget *This,
        const D2D1_COLOR_F *color,
        const D2D1_BRUSH_PROPERTIES *brushProperties,
        GH_ID2D1SolidColorBrush **solidColorBrush);
    HRESULT (STDMETHODCALLTYPE *CreateGradientStopCollection)(
        GH_ID2D1RenderTarget *This,
        const D2D1_GRADIENT_STOP *gradientStops,
        UINT gradientStopsCount,
        D2D1_GAMMA colorInterpolationGamma,
        D2D1_EXTEND_MODE extendMode,
        GH_ID2D1GradientStopCollection **gradientStopCollection);
    HRESULT (STDMETHODCALLTYPE *CreateLinearGradientBrush)(
        GH_ID2D1RenderTarget *This,
        const D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES *linearGradientBrushProperties,
        const D2D1_BRUSH_PROPERTIES *brushProperties,
        GH_ID2D1GradientStopCollection *gradientStopCollection,
        GH_ID2D1LinearGradientBrush **linearGradientBrush);
    void *CreateRadialGradientBrush;
    void *CreateCompatibleRenderTarget;
    void *CreateLayer;
    void *CreateMesh;
    void (STDMETHODCALLTYPE *DrawLine)(
        GH_ID2D1RenderTarget *This,
        D2D1_POINT_2F point0,
        D2D1_POINT_2F point1,
        GH_ID2D1Brush *brush,
        FLOAT strokeWidth,
        void *strokeStyle);
    void (STDMETHODCALLTYPE *DrawRectangle)(
        GH_ID2D1RenderTarget *This,
        const D2D1_RECT_F *rect,
        GH_ID2D1Brush *brush,
        FLOAT strokeWidth,
        void *strokeStyle);
    void (STDMETHODCALLTYPE *FillRectangle)(
        GH_ID2D1RenderTarget *This,
        const D2D1_RECT_F *rect,
        GH_ID2D1Brush *brush);
    void (STDMETHODCALLTYPE *DrawRoundedRectangle)(
        GH_ID2D1RenderTarget *This,
        const D2D1_ROUNDED_RECT *roundedRect,
        GH_ID2D1Brush *brush,
        FLOAT strokeWidth,
        void *strokeStyle);
    void (STDMETHODCALLTYPE *FillRoundedRectangle)(
        GH_ID2D1RenderTarget *This,
        const D2D1_ROUNDED_RECT *roundedRect,
        GH_ID2D1Brush *brush);
    void (STDMETHODCALLTYPE *DrawEllipse)(
        GH_ID2D1RenderTarget *This,
        const D2D1_ELLIPSE *ellipse,
        GH_ID2D1Brush *brush,
        FLOAT strokeWidth,
        void *strokeStyle);
    void (STDMETHODCALLTYPE *FillEllipse)(
        GH_ID2D1RenderTarget *This,
        const D2D1_ELLIPSE *ellipse,
        GH_ID2D1Brush *brush);
    void *DrawGeometry;
    void *FillGeometry;
    void *FillMesh;
    void *FillOpacityMask;
    void *DrawBitmap;
    void (STDMETHODCALLTYPE *DrawText)(
        GH_ID2D1RenderTarget *This,
        const WCHAR *string,
        UINT stringLength,
        GH_IDWriteTextFormat *textFormat,
        const D2D1_RECT_F *layoutRect,
        GH_ID2D1Brush *defaultForegroundBrush,
        D2D1_DRAW_TEXT_OPTIONS options,
        DWRITE_MEASURING_MODE measuringMode);
    void *DrawTextLayout;
    void *DrawGlyphRun;
    void (STDMETHODCALLTYPE *SetTransform)(GH_ID2D1RenderTarget *This, const D2D1_MATRIX_3X2_F *transform);
    void *GetTransform;
    void (STDMETHODCALLTYPE *SetAntialiasMode)(GH_ID2D1RenderTarget *This, D2D1_ANTIALIAS_MODE antialiasMode);
    void *GetAntialiasMode;
    void (STDMETHODCALLTYPE *SetTextAntialiasMode)(GH_ID2D1RenderTarget *This, D2D1_TEXT_ANTIALIAS_MODE textAntialiasMode);
    void *GetTextAntialiasMode;
    void *SetTextRenderingParams;
    void *GetTextRenderingParams;
    void *SetTags;
    void *GetTags;
    void *PushLayer;
    void *PopLayer;
    HRESULT (STDMETHODCALLTYPE *Flush)(GH_ID2D1RenderTarget *This, D2D1_TAG *tag1, D2D1_TAG *tag2);
    void *SaveDrawingState;
    void *RestoreDrawingState;
    void (STDMETHODCALLTYPE *PushAxisAlignedClip)(GH_ID2D1RenderTarget *This, const D2D1_RECT_F *clipRect, D2D1_ANTIALIAS_MODE antialiasMode);
    void (STDMETHODCALLTYPE *PopAxisAlignedClip)(GH_ID2D1RenderTarget *This);
    void (STDMETHODCALLTYPE *Clear)(GH_ID2D1RenderTarget *This, const D2D1_COLOR_F *clearColor);
    void (STDMETHODCALLTYPE *BeginDraw)(GH_ID2D1RenderTarget *This);
    HRESULT (STDMETHODCALLTYPE *EndDraw)(GH_ID2D1RenderTarget *This, D2D1_TAG *tag1, D2D1_TAG *tag2);
    void *GetPixelFormat;
    void (STDMETHODCALLTYPE *SetDpi)(GH_ID2D1RenderTarget *This, FLOAT dpiX, FLOAT dpiY);
    void (STDMETHODCALLTYPE *GetDpi)(GH_ID2D1RenderTarget *This, FLOAT *dpiX, FLOAT *dpiY);
    void *GetSize;
    void *GetPixelSize;
    void *GetMaximumBitmapSize;
    void *IsSupported;
};

struct GH_ID2D1BrushVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *This, REFIID riid, void **ppvObject);
    ULONG (STDMETHODCALLTYPE *AddRef)(void *This);
    ULONG (STDMETHODCALLTYPE *Release)(void *This);
    void *GetFactory;
    void (STDMETHODCALLTYPE *SetOpacity)(GH_ID2D1Brush *This, FLOAT opacity);
    void (STDMETHODCALLTYPE *SetTransform)(GH_ID2D1Brush *This, const D2D1_MATRIX_3X2_F *transform);
    FLOAT (STDMETHODCALLTYPE *GetOpacity)(GH_ID2D1Brush *This);
    void *GetTransform;
};

struct GH_ID2D1SolidColorBrushVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *This, REFIID riid, void **ppvObject);
    ULONG (STDMETHODCALLTYPE *AddRef)(void *This);
    ULONG (STDMETHODCALLTYPE *Release)(void *This);
    void *GetFactory;
    void (STDMETHODCALLTYPE *SetOpacity)(GH_ID2D1Brush *This, FLOAT opacity);
    void (STDMETHODCALLTYPE *SetTransform)(GH_ID2D1Brush *This, const D2D1_MATRIX_3X2_F *transform);
    FLOAT (STDMETHODCALLTYPE *GetOpacity)(GH_ID2D1Brush *This);
    void *GetTransform;
    void (STDMETHODCALLTYPE *SetColor)(GH_ID2D1SolidColorBrush *This, const D2D1_COLOR_F *color);
    void *GetColor;
};

struct GH_ID2D1LinearGradientBrushVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *This, REFIID riid, void **ppvObject);
    ULONG (STDMETHODCALLTYPE *AddRef)(void *This);
    ULONG (STDMETHODCALLTYPE *Release)(void *This);
    void *GetFactory;
    void (STDMETHODCALLTYPE *SetOpacity)(GH_ID2D1Brush *This, FLOAT opacity);
    void (STDMETHODCALLTYPE *SetTransform)(GH_ID2D1Brush *This, const D2D1_MATRIX_3X2_F *transform);
    FLOAT (STDMETHODCALLTYPE *GetOpacity)(GH_ID2D1Brush *This);
    void *GetTransform;
    void (STDMETHODCALLTYPE *SetStartPoint)(GH_ID2D1LinearGradientBrush *This, D2D1_POINT_2F startPoint);
    void (STDMETHODCALLTYPE *SetEndPoint)(GH_ID2D1LinearGradientBrush *This, D2D1_POINT_2F endPoint);
    void *GetStartPoint;
    void *GetEndPoint;
    void *GetGradientStopCollection;
};

struct GH_IDWriteFactoryVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *This, REFIID riid, void **ppvObject);
    ULONG (STDMETHODCALLTYPE *AddRef)(void *This);
    ULONG (STDMETHODCALLTYPE *Release)(void *This);
    void *GetSystemFontCollection;
    void *CreateCustomFontCollection;
    void *RegisterFontCollectionLoader;
    void *UnregisterFontCollectionLoader;
    void *CreateFontFileReference;
    void *CreateCustomFontFileReference;
    void *CreateFontFace;
    void *CreateRenderingParams;
    void *CreateMonitorRenderingParams;
    void *CreateCustomRenderingParams;
    void *RegisterFontFileLoader;
    void *UnregisterFontFileLoader;
    HRESULT (STDMETHODCALLTYPE *CreateTextFormat)(
        GH_IDWriteFactory *This,
        const WCHAR *familyName,
        void *fontCollection,
        GH_DWRITE_FONT_WEIGHT fontWeight,
        GH_DWRITE_FONT_STYLE fontStyle,
        GH_DWRITE_FONT_STRETCH fontStretch,
        FLOAT fontSize,
        const WCHAR *localeName,
        GH_IDWriteTextFormat **textFormat);
    void *CreateTypography;
    void *GetGdiInterop;
    void *CreateTextLayout;
    void *CreateGdiCompatibleTextLayout;
    void *CreateEllipsisTrimmingSign;
    void *CreateTextAnalyzer;
    void *CreateNumberSubstitution;
    void *CreateGlyphRunAnalysis;
};

struct GH_IDWriteTextFormatVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *This, REFIID riid, void **ppvObject);
    ULONG (STDMETHODCALLTYPE *AddRef)(void *This);
    ULONG (STDMETHODCALLTYPE *Release)(void *This);
    HRESULT (STDMETHODCALLTYPE *SetTextAlignment)(GH_IDWriteTextFormat *This, GH_DWRITE_TEXT_ALIGNMENT alignment);
    HRESULT (STDMETHODCALLTYPE *SetParagraphAlignment)(GH_IDWriteTextFormat *This, GH_DWRITE_PARAGRAPH_ALIGNMENT alignment);
    HRESULT (STDMETHODCALLTYPE *SetWordWrapping)(GH_IDWriteTextFormat *This, GH_DWRITE_WORD_WRAPPING wrapping);
};

/* Factory entry points linked via d2d1.lib and dwrite.lib */
HRESULT WINAPI DWriteCreateFactory(GH_DWRITE_FACTORY_TYPE factoryType, REFIID iid, void **factory);

static const IID GH_IID_ID2D1Factory = {
    0x06152247, 0x6f50, 0x465a, { 0x92, 0x45, 0x11, 0x8b, 0xfd, 0x3b, 0x60, 0x07 }
};
static const IID GH_IID_IDWriteFactory = {
    0xb859ee5a, 0xd838, 0x4b5b, { 0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48 }
};

#define GH_SAFE_RELEASE(p) do { if (p) { (p)->lpVtbl->Release(p); (p) = NULL; } } while (0)

#ifdef __cplusplus
}
#endif

#endif /* GH_D2D_SHIM_H */
