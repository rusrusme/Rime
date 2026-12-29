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
    vec3 biased_pos   = world_pos + N * normal_bias;

    vec4 light_clip   = u_LightSpaceMatrices[cascade] * vec4(biased_pos, 1.0);
    vec3 proj_coords  = light_clip.xyz / light_clip.w;
    proj_coords       = proj_coords * 0.5 + 0.5;

    if (proj_coords.z > 1.0) {
        return 1.0;
    }

    float depth_bias = u_ShadowParams.x * (1.0 + float(cascade) * 0.5);
    float current_z  = proj_coords.z - depth_bias;
    vec2 texel_size  = 1.0 / vec2(textureSize(u_ShadowMap, 0).xy);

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

    float ndotl   = max(dot(N, L), 0.0);
    int cascade   = select_shadow_cascade(view_depth);
    float shadow  = sample_shadow_cascade(cascade, world_pos, N, ndotl);

    // Blend smoothly across the outer 15% of each cascade into the next cascade
    if (cascade < 3) {
        float split_near  = (cascade == 0) ? 0.0 : u_CascadeSplits[cascade - 1];
        float split_far   = u_CascadeSplits[cascade];
        float blend_band  = (split_far - split_near) * 0.15;
        float blend_start = split_far - blend_band;

        if (view_depth > blend_start) {
            float t         = clamp((view_depth - blend_start) / max(blend_band, 1e-4), 0.0, 1.0);
            float next_shad = sample_shadow_cascade(cascade + 1, world_pos, N, ndotl);
            shadow          = mix(shadow, next_shad, t);
        }
    }

    // Fade shadows smoothly out near the far shadow distance
    float fade_start = u_CascadeSplits.w * 0.85;
    float fade       = 1.0 - smoothstep(fade_start, u_CascadeSplits.w, view_depth);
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