#version 460
/* The shading documented in n2o/render.h, for both the 3D and the 2D path. Built twice: with MOVING for the meshes whose
 * parts follow handles. */
layout(set = 0, binding = 0, std140) uniform View {
    vec4 view[3];           /* rows: world -> eye */
    vec4 proj;              /* 3D: x scale, y scale, z scale, z offset. 2D: x, y scale, x, y offset */
    vec4 light_dir[3];
    vec4 light_color[3];
    vec4 ambient;
    vec4 far_color;
    vec4 fade;              /* a, b, z_near */
    vec4 tube_fade;
} u;
layout(push_constant) uniform Draw {
    vec4 model[3];
    vec4 color;
    uint flags;
    float path;
#ifdef MOVING
    uint first_handle, handle_count;
#endif
} d;
#ifdef MOVING
layout(set = 2, binding = 0, std430) readonly buffer Handles { vec4 handles[]; };
layout(location = 4) in uvec2 in_handle;
layout(location = 5) in vec2 in_weight;

vec3 moved(uint i) { return in_handle[i] < d.handle_count ? in_weight[i] * handles[d.first_handle + in_handle[i]].xyz : vec3(0.0); }
#endif

const uint LIT = 1, FADE = 2, FADE_TUBE = 8, FLAT_2D = 256;

layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec2 in_uv;
layout(location = 2) in vec4 in_color;
layout(location = 3) in vec4 in_normal;
layout(location = 0) out vec4 out_color;
layout(location = 1) out vec2 out_uv;
invariant gl_Position;

vec3 affine(vec4 rows[3], vec4 v) { return vec3(dot(rows[0], v), dot(rows[1], v), dot(rows[2], v)); }

void main()
{
    vec4 color = in_color * d.color;
#ifdef MOVING
    const vec3 world = affine(d.model, vec4(in_pos + (moved(0) + moved(1)), 1.0));
#else
    const vec3 world = affine(d.model, vec4(in_pos, 1.0));
#endif
    out_uv = in_uv;
    if ((d.flags & FLAT_2D) != 0) {
        gl_Position = vec4(world.xy * u.proj.xy + u.proj.zw, 0.0, 1.0);
        out_color = clamp(color, 0.0, 1.0);
        return;
    }
    const vec3 eye = affine(u.view, vec4(world, 1.0));
    gl_Position = vec4(eye.xy * u.proj.xy, eye.z * u.proj.z + u.proj.w, eye.z);
    if ((d.flags & FADE_TUBE) != 0) {        /* the normal carries the ring number, not a direction */
        const float rings = dot(in_normal.xyz, vec3(127.0, 127.0 * 128.0, 1.0)) + d.path;
        const float f = max(u.tube_fade.x + u.tube_fade.y * rings, u.tube_fade.z + u.tube_fade.w * rings);
        out_color = vec4(clamp(mix(color.rgb, u.far_color.rgb, clamp(f, 0.0, 1.0)), 0.0, 1.0), min(color.a, 1.0));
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
    out_color = clamp(color, 0.0, 1.0);     /* saturates per vertex, as the GTE and the PICA200 do */
}
