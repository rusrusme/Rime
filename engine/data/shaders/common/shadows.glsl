#pragma once

layout(std140, binding = 4) uniform ShadowData {
    mat4 u_LightSpaceMatrices[4];
    vec4 u_CascadeSplits;
    vec4 u_CascadeTexelSizes;
    vec4 u_ShadowParams; // x = depth_bias, y = normal_bias (texels), z = enabled (0/1), w = debug_cascades (0/1)
};

layout(binding = 5) uniform sampler2DArrayShadow u_ShadowMap;

int select_shadow_cascade(float view_depth) {
    if (view_depth < u_CascadeSplits.x) return 0;
    if (view_depth < u_CascadeSplits.y) return 1;
    if (view_depth < u_CascadeSplits.z) return 2;
    return 3;
}

float sample_shadow_cascade(int cascade, vec3 world_pos, vec3 N, float ndotl) {
    // Normal-offset bias scaled by this cascade's world-space texel size
    float texel_world = u_CascadeTexelSizes[cascade];
    float normal_bias = u_ShadowParams.y * texel_world * (1.0 - 0.5 * ndotl);
    vec3 biased_pos = world_pos + N * normal_bias;

    vec4 light_clip = u_LightSpaceMatrices[cascade] * vec4(biased_pos, 1.0);
    vec3 proj_coords = light_clip.xyz / light_clip.w;
    proj_coords = proj_coords * 0.5 + 0.5;

    if (proj_coords.z > 1.0) {
        return 1.0;
    }

    float depth_bias = u_ShadowParams.x * (1.0 + float(cascade) * 0.5);
    float current_z = proj_coords.z - depth_bias;
    vec2 texel_size = 1.0 / vec2(textureSize(u_ShadowMap, 0).xy);

    // 3x3 hardware-PCF taps (each tap performs 2x2 bilinear depth comparison)
    float visibility = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 uv = proj_coords.xy + vec2(x, y) * texel_size;
            visibility += texture(u_ShadowMap, vec4(uv, float(cascade), current_z));
        }
    }
    return visibility / 9.0;
}

float calculate_directional_shadow(vec3 world_pos, float view_depth, vec3 N, vec3 L) {
    if (u_ShadowParams.z < 0.5 || view_depth > u_CascadeSplits.w) {
        return 1.0;
    }

    float ndotl = max(dot(N, L), 0.0);
    int cascade = select_shadow_cascade(view_depth);
    float shadow = sample_shadow_cascade(cascade, world_pos, N, ndotl);

    // Blend smoothly across the outer 15% of each cascade into the next cascade
    if (cascade < 3) {
        float split_near = (cascade == 0) ? 0.0 : u_CascadeSplits[cascade - 1];
        float split_far = u_CascadeSplits[cascade];
        float blend_band = (split_far - split_near) * 0.15;
        float blend_start = split_far - blend_band;

        if (view_depth > blend_start) {
            float t = clamp((view_depth - blend_start) / max(blend_band, 1e-4), 0.0, 1.0);
            float next_shad = sample_shadow_cascade(cascade + 1, world_pos, N, ndotl);
            shadow = mix(shadow, next_shad, t);
        }
    }

    // Fade shadows smoothly out near the far shadow distance
    float fade_start = u_CascadeSplits.w * 0.85;
    float fade = 1.0 - smoothstep(fade_start, u_CascadeSplits.w, view_depth);
    return mix(1.0, shadow, fade);
}

vec3 shadow_cascade_debug_tint(float view_depth) {
    if (view_depth > u_CascadeSplits.w) return vec3(1.0);
    int c = select_shadow_cascade(view_depth);
    if (c == 0) return vec3(1.0, 0.45, 0.45);
    if (c == 1) return vec3(0.45, 1.0, 0.45);
    if (c == 2) return vec3(0.45, 0.65, 1.0);
    return vec3(1.0, 0.95, 0.45);
}

layout(std140, binding = 7) uniform PointShadowData {
// x = shadow cubemap index (< 0.0 unshadowed), y = near_plane, z = far_plane, w = unused
    vec4 u_PointLightShadowInfo[16];
// x = depth_bias (world meters), y = normal_bias (texels), z = enabled (0/1), w = pcf_radius (texels)
    vec4 u_PointShadowParams;
};

layout(binding = 7) uniform samplerCubeArrayShadow u_PointShadowMap;

const vec2 kPointShadowOffsets[9] = vec2[](
        vec2(0.000, 0.000),
        vec2(0.500, 0.000),
        vec2(-0.500, 0.000),
        vec2(0.000, 0.500),
        vec2(0.000, -0.500),
        vec2(0.707, 0.707),
        vec2(-0.707, 0.707),
        vec2(0.707, -0.707),
        vec2(-0.707, -0.707)
);

float calculate_point_shadow(uint light_index, vec3 light_pos, vec3 world_pos, vec3 N, vec3 L) {
    if (u_PointShadowParams.z < 0.5) {
        return 1.0;
    }

    vec4 info = u_PointLightShadowInfo[light_index];
    if (info.x < 0.0) {
        return 1.0;
    }

    float near_p = info.y;
    float far_p = info.z;

    vec3 raw_vec = world_pos - light_pos;
    float raw_dist = length(raw_vec);
    if (raw_dist >= far_p || raw_dist <= near_p) {
        return 1.0;
    }

    float shadow_res = float(max(textureSize(u_PointShadowMap, 0).x, 1));
    float texel_world = (2.0 * raw_dist) / shadow_res;
    float ndotl = max(dot(N, L), 0.0);

    // World-space normal offset scaled by distance-proportional shadow texel size
    float normal_bias = u_PointShadowParams.y * texel_world * (1.0 - 0.5 * ndotl);
    vec3 biased_vec = (world_pos + N * normal_bias) - light_pos;

    // Project dominant axis distance into OpenGL [0, 1] perspective depth
    vec3 abs_v = abs(biased_vec);
    float d = max(abs_v.x, max(abs_v.y, abs_v.z));
    float d_biased = max(d - u_PointShadowParams.x, near_p);
    float ref_z = clamp(
            (far_p / (far_p - near_p)) - (far_p * near_p) / ((far_p - near_p) * d_biased),
            0.0, 1.0
    );

    // 9-tap hardware-PCF disk in the tangent plane perpendicular to the lookup ray
    vec3 dir = normalize(biased_vec);
    vec3 up_vec = (abs(dir.y) < 0.99) ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(up_vec, dir));
    vec3 bitangent = cross(dir, tangent);
    float radius = u_PointShadowParams.w * texel_world;

    float visibility = 0.0;
    for (int i = 0; i < 9; ++i) {
        vec2 off = kPointShadowOffsets[i] * radius;
        vec3 sample_dir = biased_vec + tangent * off.x + bitangent * off.y;
        visibility += texture(u_PointShadowMap, vec4(sample_dir, info.x), ref_z);
    }
    return visibility / 9.0;
}