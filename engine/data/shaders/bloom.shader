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
layout(binding = 0) uniform sampler2D u_SourceTexture;
out vec4 o_Color;

#ifdef BLOOM_DOWNSAMPLE
uniform vec2  u_SrcTexelSize;
uniform int   u_FirstPass;
uniform float u_Threshold;
uniform float u_SoftKnee;

vec3 sanitize_hdr(vec3 c) {
    return clamp(max(c, vec3(0.0)), vec3(0.0), vec3(65000.0));
}

vec3 prefilter(vec3 c) {
    float brightness   = max(c.r, max(c.g, c.b));
    float knee         = u_Threshold * u_SoftKnee + 1e-5;
    float soft         = clamp(brightness - u_Threshold + knee, 0.0, 2.0 * knee);
    soft               = (soft * soft) / (4.0 * knee);
    float contribution = max(soft, brightness - u_Threshold) / max(brightness, 1e-5);
    return c * max(contribution, 0.0);
}

float karis_weight(vec3 c) {
    float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
    return 1.0 / (1.0 + luma);
}

vec3 sample_src(vec2 uv) {
    vec3 c = sanitize_hdr(texture(u_SourceTexture, uv).rgb);
    return (u_FirstPass != 0) ? prefilter(c) : c;
}

void main() {
    // 13-tap box filter (Jimenez, SIGGRAPH 2014)
    vec2 t = u_SrcTexelSize;
    vec3 a = sample_src(v_UV + vec2(-2.0,  2.0) * t);
    vec3 b = sample_src(v_UV + vec2( 0.0,  2.0) * t);
    vec3 c = sample_src(v_UV + vec2( 2.0,  2.0) * t);

    vec3 d = sample_src(v_UV + vec2(-2.0,  0.0) * t);
    vec3 e = sample_src(v_UV);
    vec3 f = sample_src(v_UV + vec2( 2.0,  0.0) * t);

    vec3 g = sample_src(v_UV + vec2(-2.0, -2.0) * t);
    vec3 h = sample_src(v_UV + vec2( 0.0, -2.0) * t);
    vec3 i = sample_src(v_UV + vec2( 2.0, -2.0) * t);

    vec3 j = sample_src(v_UV + vec2(-1.0,  1.0) * t);
    vec3 k = sample_src(v_UV + vec2( 1.0,  1.0) * t);
    vec3 l = sample_src(v_UV + vec2(-1.0, -1.0) * t);
    vec3 m = sample_src(v_UV + vec2( 1.0, -1.0) * t);

    vec3 g0 = (j + k + l + m) * 0.25;
    vec3 g1 = (a + b + d + e) * 0.25;
    vec3 g2 = (b + c + e + f) * 0.25;
    vec3 g3 = (d + e + g + h) * 0.25;
    vec3 g4 = (e + f + h + i) * 0.25;

    vec3 result;
    if (u_FirstPass != 0) {
        float w0 = 0.5   * karis_weight(g0);
        float w1 = 0.125 * karis_weight(g1);
        float w2 = 0.125 * karis_weight(g2);
        float w3 = 0.125 * karis_weight(g3);
        float w4 = 0.125 * karis_weight(g4);
        result   = (g0 * w0 + g1 * w1 + g2 * w2 + g3 * w3 + g4 * w4) / max(w0 + w1 + w2 + w3 + w4, 1e-5);
    }
    else {
        result = g0 * 0.5 + (g1 + g2 + g3 + g4) * 0.125;
    }

    o_Color = vec4(max(result, vec3(0.0)), 1.0);
}
#endif

#ifdef BLOOM_UPSAMPLE
uniform vec2 u_FilterRadius;

void main() {
    // 9-tap 3x3 tent filter (accumulated additively into the next higher mip)
    float x = u_FilterRadius.x;
    float y = u_FilterRadius.y;

    vec3 a = texture(u_SourceTexture, v_UV + vec2(-x,  y)).rgb;
    vec3 b = texture(u_SourceTexture, v_UV + vec2( 0,  y)).rgb;
    vec3 c = texture(u_SourceTexture, v_UV + vec2( x,  y)).rgb;

    vec3 d = texture(u_SourceTexture, v_UV + vec2(-x,  0)).rgb;
    vec3 e = texture(u_SourceTexture, v_UV).rgb;
    vec3 f = texture(u_SourceTexture, v_UV + vec2( x,  0)).rgb;

    vec3 g = texture(u_SourceTexture, v_UV + vec2(-x, -y)).rgb;
    vec3 h = texture(u_SourceTexture, v_UV + vec2( 0, -y)).rgb;
    vec3 i = texture(u_SourceTexture, v_UV + vec2( x, -y)).rgb;

    vec3 color = e * 4.0 + (b + d + f + h) * 2.0 + (a + c + g + i);
    o_Color    = vec4(color * (1.0 / 16.0), 1.0);
}
#endif