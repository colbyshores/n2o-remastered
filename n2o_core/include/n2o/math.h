/* Float maths for the port. No double anywhere (AGENTS.md F1).
 * World space: game units, +x right, +y up, +z forward (left-handed). Angles are radians. */
#ifndef N2O_MATH_H
#define N2O_MATH_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#define N2O_PI 3.14159265f
#define N2O_TAU 6.28318531f

typedef struct { float x, y, z; } n2o_vec3;

/* Rows of a 3x4 affine matrix: out[i] = m[i][0]*x + m[i][1]*y + m[i][2]*z + m[i][3]. */
typedef struct { float m[3][4]; } n2o_mat34;

typedef struct { n2o_vec3 pos, right, up, fwd; } n2o_frame;     /* unit, orthogonal axes */

static inline n2o_vec3 n2o_v3(float x, float y, float z) { return (n2o_vec3){ x, y, z }; }
static inline n2o_vec3 n2o_add(n2o_vec3 a, n2o_vec3 b) { return n2o_v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline n2o_vec3 n2o_sub(n2o_vec3 a, n2o_vec3 b) { return n2o_v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline n2o_vec3 n2o_scale(n2o_vec3 a, float s) { return n2o_v3(a.x * s, a.y * s, a.z * s); }
static inline float n2o_dot(n2o_vec3 a, n2o_vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline n2o_vec3 n2o_cross(n2o_vec3 a, n2o_vec3 b)
{
    return n2o_v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static inline n2o_vec3 n2o_normalize(n2o_vec3 a)
{
    const float len = sqrtf(n2o_dot(a, a));
    return len > 0.0f ? n2o_scale(a, 1.0f / len) : a;
}
static inline float n2o_clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* Exactly b at t >= 1, so the frame that ends a step shows the step's own pose. */
static inline float n2o_lerp(float a, float b, float t) { return t >= 1.0f ? b : a + (b - a) * t; }
static inline n2o_vec3 n2o_lerp3(n2o_vec3 a, n2o_vec3 b, float t)
{
    return n2o_v3(n2o_lerp(a.x, b.x, t), n2o_lerp(a.y, b.y, t), n2o_lerp(a.z, b.z, t));
}
/* The short way round. */
float n2o_lerp_angle(float a, float b, float t);

n2o_vec3 n2o_rotate(n2o_vec3 v, n2o_vec3 unit_axis, float angle);
n2o_mat34 n2o_mat_identity(void);
n2o_mat34 n2o_mat_mul(const n2o_mat34* a, const n2o_mat34* b);          /* a * b */
n2o_mat34 n2o_mat_basis(n2o_vec3 right, n2o_vec3 up, n2o_vec3 fwd, n2o_vec3 pos);
n2o_mat34 n2o_mat_view(n2o_vec3 right, n2o_vec3 up, n2o_vec3 fwd, n2o_vec3 pos); /* world -> eye */
n2o_vec3 n2o_mat_point(const n2o_mat34* m, n2o_vec3 p);

#endif
