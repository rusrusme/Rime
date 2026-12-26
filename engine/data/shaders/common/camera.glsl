#pragma once

layout(std140, binding = 0) uniform Camera {
    mat4 u_View;
    mat4 u_Projection;
    mat4 u_ViewProjection;
    vec4 u_CameraPosition;
};

vec3 camera_position() {
    return u_CameraPosition.xyz;
}

vec3 camera_view_dir(vec3 world_pos) {
    return normalize(u_CameraPosition.xyz - world_pos);
}