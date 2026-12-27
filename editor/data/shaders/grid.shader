#version 460 core

#common
layout(std140, binding = 2) uniform Grid {
    mat4  u_View;
    mat4  u_Projection;
    mat4  u_InvView;
    mat4  u_InvProjection;
    vec4  u_CameraPosition;
    float u_NearClip;
    float u_FarClip;
    float u_GridScale;
    float u_FadeDistance;
};

#vert
const vec2 kQuadPositions[6] = vec2[](
    vec2(-1.0, -1.0),
    vec2( 1.0, -1.0),
    vec2( 1.0,  1.0),
    vec2(-1.0, -1.0),
    vec2( 1.0,  1.0),
    vec2(-1.0,  1.0)
);

out vec3 v_NearPoint;
out vec3 v_FarPoint;

vec3 unproject_point(float x, float y, float z) {
    vec4 world_pos = u_InvView * u_InvProjection * vec4(x, y, z, 1.0);
    return world_pos.xyz / world_pos.w;
}

void main() {
    vec2 pos = kQuadPositions[gl_VertexID];
    v_NearPoint = unproject_point(pos.x, pos.y, -1.0);
    v_FarPoint  = unproject_point(pos.x, pos.y,  1.0);
    gl_Position = vec4(pos, 0.0, 1.0);
}

#frag
in vec3 v_NearPoint;
in vec3 v_FarPoint;

out vec4 o_Color;

float compute_depth(vec3 pos) {
    vec4 clip_pos = u_Projection * u_View * vec4(pos, 1.0);
    float ndc_depth = clip_pos.z / clip_pos.w;
    return ndc_depth * 0.5 + 0.5;
}

float grid_line(vec2 coord, float spacing, out float lod_fade) {
    vec2 scaled = coord / spacing;
    vec2 deriv = fwidth(scaled);
    vec2 grid = abs(fract(scaled - 0.5) - 0.5) / max(deriv, vec2(1e-5));
    float line = 1.0 - min(min(grid.x, grid.y), 1.0);

    // Fade lines out as cells shrink below ~2 pixels to prevent horizon moire
    lod_fade = 1.0 - smoothstep(0.25, 1.0, max(deriv.x, deriv.y));
    return line * lod_fade;
}

void main() {
    float denom = v_FarPoint.y - v_NearPoint.y;
    if (abs(denom) < 1e-6) {
        discard;
    }

    float t = -v_NearPoint.y / denom;
    if (t <= 0.0 || t >= 1.0) {
        discard;
    }

    vec3 world_pos = v_NearPoint + t * (v_FarPoint - v_NearPoint);
    gl_FragDepth = compute_depth(world_pos);

    float scale = max(u_GridScale, 1e-4);

    float minor_lod = 0.0;
    float major_lod = 0.0;
    float minor = grid_line(world_pos.xz, scale, minor_lod);
    float major = grid_line(world_pos.xz, scale * 10.0, major_lod);

    // Screen-space anti-aliased world X (red) and Z (blue) axes
    vec2 axis_deriv = fwidth(world_pos.xz);
    float x_axis = 1.0 - min(abs(world_pos.z) / max(axis_deriv.y * 1.5, 1e-5), 1.0);
    float z_axis = 1.0 - min(abs(world_pos.x) / max(axis_deriv.x * 1.5, 1e-5), 1.0);

    vec3 minor_color = vec3(0.32, 0.32, 0.35);
    vec3 major_color = vec3(0.50, 0.50, 0.54);
    vec3 x_color     = vec3(0.85, 0.25, 0.25);
    vec3 z_color     = vec3(0.25, 0.48, 0.90);

    vec3 color = minor_color;
    float alpha = minor * 0.35;

    if (major > 0.0) {
        color = mix(color, major_color, major);
        alpha = max(alpha, major * 0.65);
    }

    if (x_axis > 0.0) {
        color = mix(color, x_color, x_axis);
        alpha = max(alpha, x_axis * 0.9);
    }

    if (z_axis > 0.0) {
        color = mix(color, z_color, z_axis);
        alpha = max(alpha, z_axis * 0.9);
    }

    float dist = length(world_pos.xz - u_CameraPosition.xz);
    float distance_fade = 1.0 - smoothstep(u_FadeDistance * 0.25, u_FadeDistance, dist);
    alpha *= distance_fade;

    if (alpha <= 0.001) {
        discard;
    }

    o_Color = vec4(color, alpha);
}