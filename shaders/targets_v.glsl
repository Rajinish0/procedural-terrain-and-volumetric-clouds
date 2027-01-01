#version 430 core

// Bottles, cans, the board where they stand, and the revolver, see Targets

layout (location = 0) in vec3 aPosition;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec3 aColor;
layout (location = 3) in float aMaterial;

uniform mat4 model;
uniform mat4 view;
uniform mat4 proj;
uniform vec4 planeNorm;

out vec3 local;
out vec3 world;
out vec3 normal;
out vec3 color;
flat out int material;

void main(){
    local = aPosition;
    vec4 p = model * vec4(aPosition, 1.0);
    normal = mat3(model) * aNormal;
    world = p.xyz;
    color = aColor;
    material = int(aMaterial + 0.5);
    gl_ClipDistance[0] = dot(p, planeNorm);
    gl_Position = proj * view * p;
}
