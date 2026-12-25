#version 430 core

layout (location =0) in vec2 aPos;

uniform mat4 proj;
uniform mat4 view;
uniform mat4 model;

out vec4 clipPos;
out vec3 worldPos;

void main(){
    vec4 world = model * vec4(aPos, 0.0, 1.0);
    worldPos = world.xyz;
    clipPos = proj * view * world;
    gl_Position = clipPos;
}
