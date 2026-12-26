#version 430 core

// see Villages::createMeshes and Village::Building

layout (location = 0) in vec3 aScale;
layout (location = 1) in vec3 aOffset;
layout (location = 2) in vec2 aRoofMaterial;
layout (location = 3) in vec4 positionYaw;
layout (location = 4) in vec4 sizeRoof;
layout (location = 5) in vec4 colorSeed;
layout (location = 6) in vec4 roofWindows;
layout (location = 7) in vec4 horizonsA;
layout (location = 8) in vec4 horizonsB;
layout (location = 9) in vec4 horizonsC;

uniform mat4 view;
uniform mat4 proj;
uniform vec4 planeNorm;
uniform int type; // Village::Type
uniform float time;
uniform vec3 sunDirection;
uniform vec4 horizonWeights[3];

out vec3 local;
out vec3 world;
flat out vec3 size;
flat out vec4 color;
flat out vec4 roofColor;
flat out int meshMaterial;
flat out float sunlit;

void main(){
    size = sizeRoof.xyz;
    local = aScale * vec3(0.5, 1.0, 0.5) * size + aOffset + vec3(0.0, aRoofMaterial.x * sizeRoof.w, 0.0);

    vec3 p = local;
    if (type == 4){ // boats
        float t = time * 1.1 + colorSeed.a * 60.0;
        float roll = 0.05 * sin(t), pitch = 0.025 * sin(t * 0.8 + 1.0);
        p.y += p.z * roll + p.x * pitch + 0.05 * sin(t * 0.7);
    }
    float s = sin(positionYaw.w), c = cos(positionYaw.w);
    world = positionYaw.xyz + vec3(p.x * c + p.z * s, p.y, p.z * c - p.x * s);

    color = colorSeed;
    roofColor = roofWindows;
    meshMaterial = int(aRoofMaterial.y + 0.5);

    // are the mountains in the way? The same as in terrain.glsl
    float horizon = dot(horizonsA, horizonWeights[0]) + dot(horizonsB, horizonWeights[1]) + dot(horizonsC, horizonWeights[2]);
    sunlit = smoothstep(-0.05, 0.05, asin(clamp(sunDirection.y, -1.0, 1.0)) - horizon * 1.5707963);

    gl_ClipDistance[0] = dot(vec4(world, 1.0), planeNorm);
    gl_Position = proj * view * vec4(world, 1.0);
}
