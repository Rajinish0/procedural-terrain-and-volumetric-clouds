#version 430 core

// The cars and what stands along a race track, see RaceModels

layout (location = 0) in vec3 aPosition;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec3 aColor;
layout (location = 3) in float aMaterial;

uniform mat4 model;
uniform mat4 view;
uniform mat4 proj;
uniform vec4 planeNorm;
uniform float time;

out vec3 local;
out vec3 world;
out vec3 normal;
out vec3 color;
flat out int material;

void main(){
    local = aPosition;
    vec4 p = model * vec4(aPosition, 1.0);
    normal = mat3(model) * aNormal;
    if (aMaterial > 7.5 && aMaterial < 8.5){ // CLOTH, color.x is the distance from its pole
        float phase = aColor.x * 5.5 - time * 7.0 + p.x * 0.7 + p.z * 0.9;
        vec3 across = normalize(normal);
        p.xyz += across * sin(phase) * 0.085 * aColor.x;
        p.y -= 0.05 * aColor.x * aColor.x * (1.0 + 0.6 * sin(time * 2.1 + p.x));
    }
    world = p.xyz;
    color = aColor;
    material = int(aMaterial + 0.5);
    gl_ClipDistance[0] = dot(p, planeNorm);
    gl_Position = proj * view * p;
}
