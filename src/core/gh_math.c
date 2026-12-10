#include "core/gh_math.h"

#include <string.h>

GhQuat gh_quat_identity(void) {
    GhQuat q = { 0.0f, 0.0f, 0.0f, 1.0f };
    return q;
}

GhQuat gh_quat_from_axis_angle(GhVec3 axis, float radians) {
    GhVec3 n = gh_v3_norm(axis);
    float half = radians * 0.5f;
    float s = sinf(half);
    GhQuat q = { n.x * s, n.y * s, n.z * s, cosf(half) };
    return gh_quat_norm(q);
}

GhQuat gh_quat_mul(GhQuat a, GhQuat b) {
    GhQuat q;
    q.x = a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y;
    q.y = a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x;
    q.z = a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w;
    q.w = a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z;
    return q;
}

GhQuat gh_quat_norm(GhQuat q) {
    float l = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (l < 1e-6f) return gh_quat_identity();
    float inv = 1.0f / l;
    q.x *= inv;
    q.y *= inv;
    q.z *= inv;
    q.w *= inv;
    return q;
}

GhQuat gh_quat_slerp(GhQuat a, GhQuat b, float t) {
    float dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (dot < 0.0f) {
        dot = -dot;
        b.x = -b.x; b.y = -b.y; b.z = -b.z; b.w = -b.w;
    }
    if (dot > 0.9995f) {
        GhQuat r = {
            gh_lerpf(a.x, b.x, t),
            gh_lerpf(a.y, b.y, t),
            gh_lerpf(a.z, b.z, t),
            gh_lerpf(a.w, b.w, t)
        };
        return gh_quat_norm(r);
    }
    float theta0 = acosf(gh_clampf(dot, -1.0f, 1.0f));
    float theta = theta0 * t;
    float sin_theta = sinf(theta);
    float sin_theta0 = sinf(theta0);
    float s0 = cosf(theta) - dot * sin_theta / sin_theta0;
    float s1 = sin_theta / sin_theta0;
    GhQuat r = {
        s0 * a.x + s1 * b.x,
        s0 * a.y + s1 * b.y,
        s0 * a.z + s1 * b.z,
        s0 * a.w + s1 * b.w
    };
    return gh_quat_norm(r);
}

GhQuat gh_quat_roll_delta(GhVec3 displacement, float radius) {
    GhVec3 horiz = gh_v3(displacement.x, 0.0f, displacement.z);
    float dist = gh_v3_len(horiz);
    if (dist < 1e-5f || radius < 1e-5f) return gh_quat_identity();
    GhVec3 dir = gh_v3_scale(horiz, 1.0f / dist);
    /* Right-handed roll: moving along dir on y-up board rolls around cross(up, dir) */
    GhVec3 axis = gh_v3_cross(gh_v3(0.0f, 1.0f, 0.0f), dir);
    float angle = dist / radius;
    return gh_quat_from_axis_angle(axis, angle);
}

GhMat4 gh_mat4_identity(void) {
    GhMat4 r;
    memset(&r, 0, sizeof(r));
    r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
    return r;
}

GhMat4 gh_mat4_mul(GhMat4 a, GhMat4 b) {
    GhMat4 r;
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            r.m[col * 4 + row] =
                a.m[0 * 4 + row] * b.m[col * 4 + 0] +
                a.m[1 * 4 + row] * b.m[col * 4 + 1] +
                a.m[2 * 4 + row] * b.m[col * 4 + 2] +
                a.m[3 * 4 + row] * b.m[col * 4 + 3];
        }
    }
    return r;
}

/* Right-handed perspective projecting Z to [0, 1] for D3D11 NDC */
GhMat4 gh_mat4_perspective_rh(float fov_y_rad, float aspect, float z_near, float z_far) {
    float f = 1.0f / tanf(fov_y_rad * 0.5f);
    GhMat4 r;
    memset(&r, 0, sizeof(r));
    r.m[0] = f / aspect;
    r.m[5] = f;
    r.m[10] = z_far / (z_near - z_far);
    r.m[11] = -1.0f;
    r.m[14] = (z_far * z_near) / (z_near - z_far);
    return r;
}

GhMat4 gh_mat4_look_at_rh(GhVec3 eye, GhVec3 target, GhVec3 up) {
    GhVec3 f = gh_v3_norm(gh_v3_sub(target, eye));
    GhVec3 s = gh_v3_norm(gh_v3_cross(f, up));
    GhVec3 u = gh_v3_cross(s, f);

    GhMat4 r = gh_mat4_identity();
    r.m[0] = s.x;  r.m[4] = s.y;  r.m[8]  = s.z;  r.m[12] = -gh_v3_dot(s, eye);
    r.m[1] = u.x;  r.m[5] = u.y;  r.m[9]  = u.z;  r.m[13] = -gh_v3_dot(u, eye);
    r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z; r.m[14] =  gh_v3_dot(f, eye);
    return r;
}

bool gh_mat4_invert(GhMat4 m_in, GhMat4 *out_inv) {
    const float *m = m_in.m;
    float inv[16];

    inv[0] = m[5]  * m[10] * m[15] - m[5]  * m[11] * m[14] - m[9]  * m[6]  * m[15] +
             m[9]  * m[7]  * m[14] + m[13] * m[6]  * m[11] - m[13] * m[7]  * m[10];
    inv[4] = -m[4]  * m[10] * m[15] + m[4]  * m[11] * m[14] + m[8]  * m[6]  * m[15] -
              m[8]  * m[7]  * m[14] - m[12] * m[6]  * m[11] + m[12] * m[7]  * m[10];
    inv[8] = m[4]  * m[9] * m[15] - m[4]  * m[11] * m[13] - m[8]  * m[5] * m[15] +
             m[8]  * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4]  * m[9] * m[14] + m[4]  * m[10] * m[13] + m[8]  * m[5] * m[14] -
               m[8]  * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];

    inv[1] = -m[1]  * m[10] * m[15] + m[1]  * m[11] * m[14] + m[9]  * m[2] * m[15] -
              m[9]  * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0]  * m[10] * m[15] - m[0]  * m[11] * m[14] - m[8]  * m[2] * m[15] +
             m[8]  * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0]  * m[9] * m[15] + m[0]  * m[11] * m[13] + m[8]  * m[1] * m[15] -
              m[8]  * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0]  * m[9] * m[14] - m[0]  * m[10] * m[13] - m[8]  * m[1] * m[14] +
              m[8]  * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];

    inv[2] = m[1]  * m[6] * m[15] - m[1]  * m[7] * m[14] - m[5]  * m[2] * m[15] +
             m[5]  * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0]  * m[6] * m[15] + m[0]  * m[7] * m[14] + m[4]  * m[2] * m[15] -
              m[4]  * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0]  * m[5] * m[15] - m[0]  * m[7] * m[13] - m[4]  * m[1] * m[15] +
              m[4]  * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0]  * m[5] * m[14] + m[0]  * m[6] * m[13] + m[4]  * m[1] * m[14] -
               m[4]  * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];

    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] -
              m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] +
             m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] -
               m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] +
              m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];

    float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (fabsf(det) < 1e-8f) return false;
    float inv_det = 1.0f / det;
    for (int i = 0; i < 16; ++i) out_inv->m[i] = inv[i] * inv_det;
    return true;
}

GhVec4 gh_mat4_mul_v4(GhMat4 m, GhVec4 v) {
    GhVec4 r;
    r.x = m.m[0] * v.x + m.m[4] * v.y + m.m[8]  * v.z + m.m[12] * v.w;
    r.y = m.m[1] * v.x + m.m[5] * v.y + m.m[9]  * v.z + m.m[13] * v.w;
    r.z = m.m[2] * v.x + m.m[6] * v.y + m.m[10] * v.z + m.m[14] * v.w;
    r.w = m.m[3] * v.x + m.m[7] * v.y + m.m[11] * v.z + m.m[15] * v.w;
    return r;
}

GhRay gh_ray_from_ndc(float ndc_x, float ndc_y, GhMat4 inv_view_proj, GhVec3 cam_pos) {
    GhVec4 near_p = gh_mat4_mul_v4(inv_view_proj, (GhVec4){ ndc_x, ndc_y, 0.0f, 1.0f });
    GhVec4 far_p  = gh_mat4_mul_v4(inv_view_proj, (GhVec4){ ndc_x, ndc_y, 1.0f, 1.0f });
    GhVec3 p0 = gh_v3(near_p.x / near_p.w, near_p.y / near_p.w, near_p.z / near_p.w);
    GhVec3 p1 = gh_v3(far_p.x / far_p.w, far_p.y / far_p.w, far_p.z / far_p.w);
    GhRay ray;
    ray.origin = cam_pos;
    ray.dir = gh_v3_norm(gh_v3_sub(p1, p0));
    return ray;
}

bool gh_ray_intersect_plane_y(GhRay ray, float plane_y, GhVec3 *out_hit) {
    if (fabsf(ray.dir.y) < 1e-6f) return false;
    float t = (plane_y - ray.origin.y) / ray.dir.y;
    if (t < 0.0f) return false;
    *out_hit = gh_v3_add(ray.origin, gh_v3_scale(ray.dir, t));
    return true;
}

bool gh_ray_intersect_sphere(GhRay ray, GhVec3 center, float radius, float *out_t) {
    GhVec3 oc = gh_v3_sub(ray.origin, center);
    float b = gh_v3_dot(oc, ray.dir);
    float c = gh_v3_dot(oc, oc) - radius * radius;
    float disc = b * b - c;
    if (disc < 0.0f) return false;
    float s = sqrtf(disc);
    float t = -b - s;
    if (t < 0.0f) t = -b + s;
    if (t < 0.0f) return false;
    if (out_t) *out_t = t;
    return true;
}
