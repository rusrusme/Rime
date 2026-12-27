#pragma once

layout(std140, binding = 2) uniform MaterialData {
    vec4  u_BaseColor;
    vec4  u_EmissiveFactor;
    float u_MetallicFactor;
    float u_RoughnessFactor;
    float u_NormalScale;
    float u_AOStrength;
    float u_AlphaCutoff;
    float _mat_pad0;
    float _mat_pad1;
    float _mat_pad2;
};

layout(binding = 0) uniform sampler2D u_AlbedoMap;
layout(binding = 1) uniform sampler2D u_NormalMap;
layout(binding = 2) uniform sampler2D u_MetallicRoughnessMap;
layout(binding = 3) uniform sampler2D u_AOMap;
layout(binding = 4) uniform sampler2D u_EmissiveMap;