#version 460
/* The shading documented in n2o/render.h, for both the 3D and the 2D path. Built three times: with MOVING for the meshes whose
 * parts follow handles, with WALLS for walls that move by themselves. */
layout(set = 0, binding = 0, std140) uniform View {
    vec4 view[3];           /* rows: world -> eye */
    vec4 proj;              /* 3D: x scale, y scale, z scale, z offset. 2D: x, y scale, x, y offset */
    vec4 light_dir[3];
    vec4 light_color[3];
    vec4 ambient;
    vec4 far_color;
    vec4 fade;              /* a, b, z_near, tube_first */
    vec4 tube_fade;
    vec4 wave;
} u;
layout(push_constant) uniform Draw {
    vec4 model[3];
    vec4 color;
    uint flags;
    float path;
#if defined(MOVING) || defined(WALLS)
    uint first_handle, handle_count, first_row;
#endif
} d;
#if defined(MOVING) || defined(WALLS)
layout(set = 2, binding = 0, std430) readonly buffer Handles { vec4 handles[]; };
#endif
#ifdef MOVING
layout(location = 4) in uvec2 in_handle;
layout(location = 5) in vec2 in_weight;

vec3 moved(uint i) { return in_handle[i] < d.handle_count ? in_weight[i] * handles[d.first_handle + in_handle[i]].xyz : vec3(0.0); }
#endif
#ifdef WALLS
layout(location = 4) in ivec4 in_right;     /* the ring's axes, 16384 = 1; w: entry in handles */
layout(location = 5) in ivec4 in_down;      /* w: entry in rows */
layout(location = 6) in ivec4 in_light;     /* 16320 = 1 */
#endif

const uint LIT = 1, FADE = 2, FADE_TUBE = 8, WAVE = 16, FLAT_2D = 256, BENT = 1024, GLOWING = 2048;

layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec2 in_uv;
layout(location = 2) in vec4 in_color;
layout(location = 3) in vec4 in_normal;
layout(location = 0) out vec4 out_color;
layout(location = 1) out vec2 out_uv;
invariant gl_Position;

vec3 affine(vec4 rows[3], vec4 v) { return vec3(dot(rows[0], v), dot(rows[1], v), dot(rows[2], v)); }

#ifdef WALLS
vec3 wall()
{
    vec3 p = in_pos;
    if (in_right.w < d.handle_count) {
        const vec2 by = handles[d.first_handle + in_right.w].xy / 16384.0;
        p += in_right.xyz * by.x + in_down.xyz * by.y;
    }
    if ((d.flags & BENT) == 0)
        return p;
    const uint row = d.first_row + in_down.w;
    return affine(vec4[3](handles[row], handles[row + 1], handles[row + 2]), vec4(p, 1.0));
}
vec3 glow() { return (d.flags & GLOWING) != 0 ? vec3(in_light.rgb) / 16320.0 : vec3(0.0); }
#else
vec3 glow() { return vec3(0.0); }
#endif

/* About sin(2 pi x), as n2o_fast_sin has it. */
vec2 wave_sin(vec2 x)
{
    x -= floor(x + 0.5);
    const vec2 y = 8.0 * x - 16.0 * x * abs(x);
    return y + 0.225 * (y * abs(y) - y);
}

void main()
{
    vec4 color = in_color * d.color;
#ifdef MOVING
    const vec3 world = affine(d.model, vec4(in_pos + (moved(0) + moved(1)), 1.0));
#elif defined(WALLS)
    const vec3 world = affine(d.model, vec4(wall(), 1.0));
#else
    const vec3 world = affine(d.model, vec4(in_pos, 1.0));
#endif
    out_uv = in_uv;
    if ((d.flags & FLAT_2D) != 0) {
        gl_Position = vec4(world.xy * u.proj.xy + u.proj.zw, 0.0, 1.0);
        out_color = clamp(color, 0.0, 1.0);
        return;
    }
    vec3 eye = affine(u.view, vec4(world, 1.0));
    if ((d.flags & WAVE) != 0 && eye.z >= 128.0)    /* the picture of a point swings by up to eight pixels */
        eye.xy -= in_normal.w * u.wave.w * eye.z * wave_sin(u.wave.x * eye.yx / eye.z + u.wave.yz);
    gl_Position = vec4(eye.xy * u.proj.xy, eye.z * u.proj.z + u.proj.w, eye.z);
    if ((d.flags & FADE_TUBE) != 0) {        /* the normal carries the ring number, not a direction */
        const float rings = max(dot(in_normal.xyz, vec3(127.0, 127.0 * 128.0, 1.0)) + d.path, u.fade.w);
        const float share = min(in_color.a * (255.0 / 128.0), 1.0);
        const float f = max(u.tube_fade.x + u.tube_fade.y * rings, u.tube_fade.z + u.tube_fade.w * rings);
        color.rgb = mix(color.rgb, u.far_color.rgb, clamp(f, 0.0, 1.0) * share) + glow();
        out_color = clamp(color, 0.0, 1.0);
        return;
    }
    if ((d.flags & LIT) != 0) {
        const vec3 turned = affine(d.model, vec4(in_normal.xyz, 0.0));
        const vec3 normal = turned / max(length(turned), 1e-6);
        vec3 light = u.ambient.rgb;
        for (int i = 0; i < 3; i++)
            light += u.light_color[i].rgb * max(0.0, dot(u.light_dir[i].xyz, normal));
        color.rgb *= light;
    }
    if ((d.flags & FADE) != 0) {
        /* A vertex beside or behind the eye takes the fade of the near plane: with its own z the
         * division changes sign and walls crossing the near plane would go to the far colour. */
        const float f = clamp(u.fade.x + u.fade.y / max(eye.z, u.fade.z), 0.0, 1.0);
        color.rgb = mix(color.rgb, u.far_color.rgb, f);
    }
    color.rgb += glow();
    out_color = clamp(color, 0.0, 1.0);     /* saturates per vertex, as the GTE and the PICA200 do */
}
