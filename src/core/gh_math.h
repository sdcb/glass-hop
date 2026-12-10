#ifndef GH_MATH_H
#define GH_MATH_H

#include <math.h>
#include <stdbool.h>

#define GH_PI 3.14159265358979323846f
#define GH_TAU 6.28318530717958647692f

typedef struct GhVec2 {
    float x, y;
} GhVec2;

typedef struct GhVec3 {
    float x, y, z;
} GhVec3;

typedef struct GhVec4 {
    float x, y, z, w;
} GhVec4;

/* Column-major 4x4 matrix (m[col*4 + row]) compatible with HLSL column_major */
typedef struct GhMat4 {
    float m[16];
} GhMat4;

/* Unit quaternion (x, y, z, w) representing 3D orientation */
typedef struct GhQuat {
    float x, y, z, w;
} GhQuat;

typedef struct GhRay {
    GhVec3 origin;
    GhVec3 dir;
} GhRay;

static inline float gh_clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float gh_lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

static inline float gh_smoothstep(float edge0, float edge1, float x) {
    float t = gh_clampf((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static inline float gh_ease_out_cubic(float t) {
    t = gh_clampf(t, 0.0f, 1.0f);
    float u = 1.0f - t;
    return 1.0f - u * u * u;
}

static inline float gh_ease_in_out_cubic(float t) {
    t = gh_clampf(t, 0.0f, 1.0f);
    return t < 0.5f ? 4.0f * t * t * t : 1.0f - powf(-2.0f * t + 2.0f, 3.0f) * 0.5f;
}

static inline GhVec3 gh_v3(float x, float y, float z) {
    GhVec3 v = { x, y, z };
    return v;
}

static inline GhVec3 gh_v3_add(GhVec3 a, GhVec3 b) {
    return gh_v3(a.x + b.x, a.y + b.y, a.z + b.z);
}

static inline GhVec3 gh_v3_sub(GhVec3 a, GhVec3 b) {
    return gh_v3(a.x - b.x, a.y - b.y, a.z - b.z);
}

static inline GhVec3 gh_v3_scale(GhVec3 a, float s) {
    return gh_v3(a.x * s, a.y * s, a.z * s);
}

static inline float gh_v3_dot(GhVec3 a, GhVec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static inline GhVec3 gh_v3_cross(GhVec3 a, GhVec3 b) {
    return gh_v3(
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    );
}

static inline float gh_v3_len(GhVec3 v) {
    return sqrtf(gh_v3_dot(v, v));
}

static inline GhVec3 gh_v3_norm(GhVec3 v) {
    float l = gh_v3_len(v);
    return l > 1e-6f ? gh_v3_scale(v, 1.0f / l) : gh_v3(0.0f, 1.0f, 0.0f);
}

static inline GhVec3 gh_v3_lerp(GhVec3 a, GhVec3 b, float t) {
    return gh_v3(gh_lerpf(a.x, b.x, t), gh_lerpf(a.y, b.y, t), gh_lerpf(a.z, b.z, t));
}

GhQuat gh_quat_identity(void);
GhQuat gh_quat_from_axis_angle(GhVec3 axis, float radians);
GhQuat gh_quat_mul(GhQuat a, GhQuat b);
GhQuat gh_quat_norm(GhQuat q);
GhQuat gh_quat_slerp(GhQuat a, GhQuat b, float t);
GhQuat gh_quat_roll_delta(GhVec3 displacement, float radius);

GhMat4 gh_mat4_identity(void);
GhMat4 gh_mat4_mul(GhMat4 a, GhMat4 b);
GhMat4 gh_mat4_perspective_rh(float fov_y_rad, float aspect, float z_near, float z_far);
GhMat4 gh_mat4_look_at_rh(GhVec3 eye, GhVec3 target, GhVec3 up);
bool gh_mat4_invert(GhMat4 m, GhMat4 *out_inv);
GhVec4 gh_mat4_mul_v4(GhMat4 m, GhVec4 v);

/* Unproject normalized device coords (ndc_x in [-1,1], ndc_y in [-1,1]) to world ray */
GhRay gh_ray_from_ndc(float ndc_x, float ndc_y, GhMat4 inv_view_proj, GhVec3 cam_pos);
bool gh_ray_intersect_plane_y(GhRay ray, float plane_y, GhVec3 *out_hit);
bool gh_ray_intersect_sphere(GhRay ray, GhVec3 center, float radius, float *out_t);

#endif /* GH_MATH_H */
