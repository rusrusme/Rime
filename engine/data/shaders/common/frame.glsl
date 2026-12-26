#pragma once

layout(std140, binding = 1) uniform Frame {
    vec2  u_ViewportSize;
    float u_Time;
    float u_DeltaTime;
};