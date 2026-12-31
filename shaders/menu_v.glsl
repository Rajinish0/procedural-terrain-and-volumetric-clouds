#version 430 core

// see Menu::draw

layout (location = 0) in vec2 aAt;
layout (location = 1) in vec2 aLocal;
layout (location = 2) in vec2 aSize;
layout (location = 3) in vec4 aColor;
layout (location = 4) in float aRadius;

uniform mat4 proj;

out vec2 local;
flat out vec2 size;
flat out vec4 color;
flat out float radius;

void main(){
    local = aLocal;
    size = aSize;
    color = aColor;
    radius = aRadius;
    gl_Position = proj * vec4(aAt, 0.0, 1.0);
}
