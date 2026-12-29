#version 460 core

#vert
out vec2 v_UV;

void main() {
    vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0,
                    (gl_VertexID == 2) ? 3.0 : -1.0);
    v_UV        = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
}

#frag
in vec2 v_UV;

layout(binding = 0) uniform sampler2D u_SceneHDR;
layout(binding = 1) uniform sampler2D u_BloomMap;

uniform int   u_ToneMapMode; // 0 = None, 1 = Reinhard, 2 = ACES
uniform float u_Exposure;
uniform float u_Gamma;
uniform float u_BloomIntensity;

out vec4 o_Color;

// Stephen Hill Rec.709 ACES fit (column-major)
const mat3 ACES_INPUT_MAT = mat3(
    vec3(0.59719, 0.07600, 0.02840),
    vec3(0.35458, 0.90834, 0.13383),
    vec3(0.04823, 0.01566, 0.83777)
);

const mat3 ACES_OUTPUT_MAT = mat3(
    vec3( 1.60475, -0.10208, -0.00327),
    vec3(-0.53108,  1.10813, -0.07276),
    vec3(-0.07367, -0.00605,  1.07602)
);

vec3 rrt_and_odt_fit(vec3 v) {
    vec3 a = v * (v + 0.0245786) - 0.000090537;
    vec3 b = v * (0.983729 * v + 0.4329510) + 0.238081;
    return a / b;
}

vec3 aces_fitted(vec3 color) {
    color = ACES_INPUT_MAT * color;
    color = rrt_and_odt_fit(color);
    color = ACES_OUTPUT_MAT * color;
    return clamp(color, 0.0, 1.0);
}

void main() {
    vec3 hdr = max(texture(u_SceneHDR, v_UV).rgb, vec3(0.0));

    if (u_BloomIntensity > 0.0) {
        vec3 bloom = max(texture(u_BloomMap, v_UV).rgb, vec3(0.0));
        hdr       += bloom * u_BloomIntensity;
    }

    vec3 color = hdr * u_Exposure;

    if (u_ToneMapMode == 2) {
        color = aces_fitted(color);
    }
    else if (u_ToneMapMode == 1) {
        color = color / (color + vec3(1.0));
    }
    else {
        color = clamp(color, 0.0, 1.0);
    }

    color   = pow(clamp(color, 0.0, 1.0), vec3(1.0 / max(u_Gamma, 1e-4)));
    o_Color = vec4(color, 1.0);
}