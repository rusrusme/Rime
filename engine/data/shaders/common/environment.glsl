#pragma once

layout(std140, binding = 5) uniform EnvironmentData {
    vec4 u_SkyZenithIntensity; // rgb = linear zenith, w = sky_intensity
    vec4 u_SkyHorizonFalloff;  // rgb = linear horizon, w = horizon_falloff
    vec4 u_SkyGroundMaxLod;    // rgb = linear ground bounce, w = cubemap max_lod
    vec4 u_SkyParams;          // x = mode (0=None,1=Procedural,2=Cubemap), y = sun_disk_cos, z = sun_disk_intensity, w = ibl_intensity
    vec4 u_FogColorDensity;    // rgb = linear fog color, w = fog_density
    vec4 u_FogParams;          // x = mode (0=None,1=Linear,2=Exp2), y = fog_start, z = fog_end, w = fog_match_sky
};

layout(binding = 6) uniform samplerCube u_SkyCubemap;

vec3 env_fresnel_schlick_roughness(float cos_theta, vec3 f0, float roughness) {
    return f0 + (max(vec3(1.0 - roughness), f0) - f0) * pow(clamp(1.0 - cos_theta, 0.0, 1.0), 5.0);
}

vec3 evaluate_procedural_sky(vec3 dir, vec3 sun_dir, vec3 sun_color, bool include_sun_disk) {
    float y          = dir.y;
    float sun_y      = sun_dir.y;
    float sunset     = pow(1.0 - clamp(sun_y, 0.0, 1.0), 3.0);
    float day_factor = smoothstep(-0.12, 0.18, sun_y);

    // Rayleigh-inspired vertical scattering gradient
    float horizon_t = pow(1.0 - clamp(y, 0.0, 1.0), mix(3.0, 6.0, clamp(u_SkyHorizonFalloff.w, 0.0, 1.0)));
    vec3 zenith     = u_SkyZenithIntensity.rgb * mix(0.05, 1.0, day_factor);
    vec3 horizon    = mix(u_SkyHorizonFalloff.rgb, vec3(1.0, 0.42, 0.16), sunset * 0.72) * mix(0.07, 1.0, day_factor);
    vec3 sky        = mix(zenith, horizon, horizon_t);

    // Mie forward scattering (Henyey-Greenstein phase around sun)
    float cos_theta = max(dot(dir, sun_dir), 0.0);
    float g         = 0.76;
    float g2        = g * g;
    float mie_phase = (1.0 - g2) / (4.0 * 3.14159265 * pow(max(1.0 + g2 - 2.0 * g * cos_theta, 1e-4), 1.5));
    vec3 sun_tint   = mix(sun_color, vec3(1.0, 0.48, 0.20), sunset * 0.65);
    float mie_mask  = smoothstep(-0.08, 0.12, y);
    sky            += sun_tint * mie_phase * mix(0.16, 0.50, sunset) * day_factor * mie_mask;

    // Crisp HDR sun disk (drives ACES + Bloom naturally)
    if (include_sun_disk && day_factor > 0.001) {
        float sun_cos = u_SkyParams.y;
        float disk    = smoothstep(sun_cos - 0.00025, sun_cos + 0.00015, dot(dir, sun_dir));
        sky          += sun_tint * u_SkyParams.z * disk * day_factor * smoothstep(-0.02, 0.04, y);
    }

    // Smooth ground hemisphere below horizon
    if (y < 0.0) {
        float ground_t = smoothstep(0.0, -0.35, y);
        vec3 ground    = u_SkyGroundMaxLod.rgb * mix(0.05, 1.0, day_factor);
        sky            = mix(horizon, ground, ground_t);
    }

    return max(sky * u_SkyZenithIntensity.w, vec3(0.0));
}

vec3 sample_sky_radiance(vec3 dir, vec3 sun_dir, vec3 sun_color, bool include_sun_disk) {
    int mode = int(u_SkyParams.x + 0.5);
    if (mode == 2) {
        return max(textureLod(u_SkyCubemap, dir, 0.0).rgb, vec3(0.0)) * u_SkyZenithIntensity.w;
    }
    if (mode == 1) {
        return evaluate_procedural_sky(dir, sun_dir, sun_color, include_sun_disk);
    }
    return vec3(0.0);
}

vec3 evaluate_environment_ambient(
        vec3 N,
        vec3 V,
        vec3 albedo,
        float metallic,
        float roughness,
        vec3 f0,
        vec3 sun_dir,
        vec3 sun_color,
        float ao,
        vec4 base_ambient) {
    int mode = int(u_SkyParams.x + 0.5);
    if (mode == 0) {
        return albedo * base_ambient.rgb * base_ambient.w * ao;
    }

    float ndotv   = max(dot(N, V), 1e-4);
    vec3 F_env    = env_fresnel_schlick_roughness(ndotv, f0, roughness);
    vec3 kD       = (vec3(1.0) - F_env) * (1.0 - metallic);
    vec3 R        = reflect(-V, N);
    float ibl_str = u_SkyParams.w;

    vec3 irradiance  = vec3(0.0);
    vec3 prefiltered = vec3(0.0);

    if (mode == 2) {
        float max_lod = u_SkyGroundMaxLod.w;
        irradiance    = max(textureLod(u_SkyCubemap, N, max_lod).rgb, vec3(0.0)) * u_SkyZenithIntensity.w;
        prefiltered   = max(textureLod(u_SkyCubemap, R, roughness * max_lod).rgb, vec3(0.0)) * u_SkyZenithIntensity.w;
    }
    else {
        float day_factor = smoothstep(-0.12, 0.18, sun_dir.y);
        vec3 sky_fill    = mix(u_SkyHorizonFalloff.rgb, u_SkyZenithIntensity.rgb, 0.55) * mix(0.08, 1.0, day_factor) * u_SkyZenithIntensity.w;
        vec3 ground_fill = u_SkyGroundMaxLod.rgb * mix(0.05, 1.0, day_factor) * u_SkyZenithIntensity.w;
        irradiance       = mix(ground_fill, sky_fill, N.y * 0.5 + 0.5);

        vec3 sharp_refl = evaluate_procedural_sky(R, sun_dir, sun_color, false);
        prefiltered     = mix(sharp_refl, irradiance, roughness * roughness);
    }

    vec3 diffuse_env = kD * albedo * (irradiance * 0.38 * ibl_str + base_ambient.rgb * base_ambient.w);
    vec3 spec_env    = prefiltered * F_env * mix(1.0, 0.25, roughness) * ibl_str;
    return (diffuse_env + spec_env) * ao;
}

vec3 apply_distance_fog(vec3 color, vec3 world_pos, vec3 cam_pos, vec3 sun_dir, vec3 sun_color) {
    int fog_mode = int(u_FogParams.x + 0.5);
    if (fog_mode == 0) {
        return color;
    }

    vec3 to_frag = world_pos - cam_pos;
    float dist   = length(to_frag);
    float factor = 0.0;

    if (fog_mode == 1) {
        factor = clamp((dist - u_FogParams.y) / max(u_FogParams.z - u_FogParams.y, 1e-4), 0.0, 1.0);
    }
    else {
        float d = dist * max(u_FogColorDensity.w, 0.0);
        factor  = 1.0 - exp(-(d * d));
    }

    vec3 fog_col = u_FogColorDensity.rgb;
    if (u_FogParams.w > 0.5 && u_SkyParams.x > 0.5) {
        vec3 view_dir    = to_frag / max(dist, 1e-4);
        vec3 horizon_dir = normalize(vec3(view_dir.x, max(view_dir.y, 0.01), view_dir.z));
        fog_col          = sample_sky_radiance(horizon_dir, sun_dir, sun_color, false);
    }

    return mix(color, fog_col, clamp(factor, 0.0, 1.0));
}