#version 430 core

// a small dot in the middle of the picture: there the gaucho aims

uniform vec2 size; // of the dot, half of the picture is 1
out vec2 at;

void main(){
    const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    at = corners[gl_VertexID];
    gl_Position = vec4(at * size, 0.0, 1.0);
}
