#version 430 core

#include "waves.glsl"

layout (location = 0) in vec2 aPos; // around the camera, in world units

uniform mat4 proj;
uniform mat4 view;
uniform vec3 camPos;
uniform float waterHeight;

out vec4 clipPos;
out vec3 worldPos;

void main(){
    worldPos = vec3(camPos.x + aPos.x, waterHeight, camPos.z + aPos.y);
    float dist = distance(worldPos, camPos);
    worldPos.y += waveHeight(worldPos.xz, dist) + wake(worldPos.xz).r;
    clipPos = proj * view * vec4(worldPos, 1.0);
    gl_Position = clipPos;
}
