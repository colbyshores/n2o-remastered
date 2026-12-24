#version 460
layout(set = 1, binding = 0) uniform sampler2D image;
layout(push_constant) uniform Draw {
    vec4 model[3];
    vec4 color;
    uint flags;
} d;

const uint TEXTURED = 512;

layout(constant_id = 0) const bool CUTOUT = false;
layout(constant_id = 1) const float ALPHA_SCALE = 1.0;      /* the PS1 modes' weight of F */

layout(location = 0) in vec4 in_color;
layout(location = 1) in vec2 in_uv;
layout(location = 0) out vec4 out_color;

void main()
{
    vec4 color = in_color;
    if ((d.flags & TEXTURED) != 0)
        color *= texture(image, in_uv) * 2.0;
    if (CUTOUT && color.a < 0.5)
        discard;
    out_color = vec4(color.rgb, min(color.a, 1.0) * ALPHA_SCALE);
}
