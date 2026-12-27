#pragma once

const uint MAX_POINT_LIGHTS = 16u;

struct DirectionalLight {
    vec4 direction_intensity; // xyz = direction toward light, w = intensity
    vec4 color_pad;           // rgb = linear color
};

struct PointLight {
    vec4 position_radius;     // xyz = world position, w = radius
    vec4 color_intensity;     // rgb = linear color, w = intensity
};

layout(std140, binding = 3) uniform LightingData {
    DirectionalLight u_DirectionalLight;
    vec4             u_Ambient; // rgb = color, w = intensity
    uint             u_PointLightCount;
    uint             _light_pad0;
    uint             _light_pad1;
    uint             _light_pad2;
    PointLight       u_PointLights[MAX_POINT_LIGHTS];
};