#include "n2o/math.h"

float n2o_lerp_angle(float a, float b, float t)
{
    if (t >= 1.0f)
        return b;
    const float d = b - a;
    return a + (d - N2O_TAU * floorf(d / N2O_TAU + 0.5f)) * t;
}

n2o_vec3 n2o_rotate(n2o_vec3 v, n2o_vec3 axis, float angle)
{
    const float c = cosf(angle), s = sinf(angle);
    const n2o_vec3 side = n2o_scale(n2o_cross(axis, v), s);
    return n2o_add(n2o_add(n2o_scale(v, c), side), n2o_scale(axis, n2o_dot(v, axis) * (1.0f - c)));
}

n2o_mat34 n2o_mat_identity(void)
{
    return (n2o_mat34){ { { 1.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f, 0.0f } } };
}

n2o_mat34 n2o_mat_mul(const n2o_mat34* a, const n2o_mat34* b)
{
    n2o_mat34 r;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++)
            r.m[i][j] = a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j] + a->m[i][2] * b->m[2][j]
                      + (j == 3 ? a->m[i][3] : 0.0f);
    return r;
}

n2o_mat34 n2o_mat_basis(n2o_vec3 r, n2o_vec3 u, n2o_vec3 f, n2o_vec3 p)
{
    return (n2o_mat34){ { { r.x, u.x, f.x, p.x }, { r.y, u.y, f.y, p.y }, { r.z, u.z, f.z, p.z } } };
}

n2o_mat34 n2o_mat_view(n2o_vec3 r, n2o_vec3 u, n2o_vec3 f, n2o_vec3 p)
{
    return (n2o_mat34){ { { r.x, r.y, r.z, -n2o_dot(r, p) },
                          { u.x, u.y, u.z, -n2o_dot(u, p) },
                          { f.x, f.y, f.z, -n2o_dot(f, p) } } };
}

n2o_vec3 n2o_mat_point(const n2o_mat34* m, n2o_vec3 p)
{
    const float (*a)[4] = m->m;
    return n2o_v3(a[0][0] * p.x + a[0][1] * p.y + a[0][2] * p.z + a[0][3],
                  a[1][0] * p.x + a[1][1] * p.y + a[1][2] * p.z + a[1][3],
                  a[2][0] * p.x + a[2][1] * p.y + a[2][2] * p.z + a[2][3]);
}
