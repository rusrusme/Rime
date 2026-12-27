// Global section (tests ShaderPreprocessor common block)
uniform mat4 u_ViewProj;
uniform mat4 u_Model;

#vert
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Tangent;

out vec3 v_Normal;
out vec2 v_UV;

void main() {
    v_Normal = mat3(transpose(inverse(u_Model))) * a_Normal;
    v_UV = a_UV;
    gl_Position = u_ViewProj * u_Model * vec4(a_Position, 1.0);
}

#frag
layout(binding = 0) uniform sampler2D u_Albedo;
uniform vec4 u_BaseColor;

in vec3 v_Normal;
in vec2 v_UV;

out vec4 o_Color;

void main() {
    vec3 n = normalize(v_Normal);
    vec3 light_dir = normalize(vec3(0.5, 1.0, 0.7));
    float ndotl = max(dot(n, light_dir), 0.15);

    vec4 tex = texture(u_Albedo, v_UV);
    o_Color = vec4(tex.rgb * u_BaseColor.rgb * ndotl, tex.a * u_BaseColor.a);
}