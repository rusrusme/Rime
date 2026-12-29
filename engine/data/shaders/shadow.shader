#version 460 core

#vert
layout(location = 0) in vec3 a_Position;
#ifdef ALPHA_TEST
layout(location = 2) in vec2 a_UV;
out vec2 v_UV;
#endif

uniform mat4 u_LightSpaceMatrix;
uniform mat4 u_Model;

void main() {
#ifdef ALPHA_TEST
    v_UV = a_UV;
#endif
    gl_Position = u_LightSpaceMatrix * u_Model * vec4(a_Position, 1.0);
}

#frag
#ifdef ALPHA_TEST
#include "common/material.glsl"
in vec2 v_UV;
#endif

void main() {
#ifdef ALPHA_TEST
    float alpha = (u_BaseColor * texture(u_AlbedoMap, v_UV)).a;
    if (alpha < u_AlphaCutoff) {
        discard;
    }
#endif
}