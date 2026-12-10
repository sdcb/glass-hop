#ifndef GH_APP_H
#define GH_APP_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <stdbool.h>

/* Run interactive Win32 desktop game */
int gh_app_run(HINSTANCE hInstance, int nCmdShow);

/* Render an offscreen high-res showcase/verification screenshot to PNG.
   scene_name: "opening", "selected", "topdown", "settings", "victory" */
int gh_app_render_screenshot(const wchar_t *scene_name, const wchar_t *out_path, UINT width, UINT height);

#endif /* GH_APP_H */
