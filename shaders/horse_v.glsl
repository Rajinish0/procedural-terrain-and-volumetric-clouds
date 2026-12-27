#version 430 core

// see HorseModel::draw

layout (location = 0) in vec3 aPosition;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aUv;
layout (location = 3) in float aLayer;
layout (location = 4) in uvec4 aBones;
layout (location = 5) in vec4 aWeights;

uniform mat4 bones[56]; // HorseModel::MAX_BONES
uniform mat4 model;
uniform mat4 view;
uniform mat4 proj;
uniform vec4 planeNorm;
uniform vec3 hairPush; // see HorsePose::getHair
uniform float time;

out vec3 local;
out vec3 world;
out vec3 normal;
out vec2 uv;
flat out int layer;

void main(){
    mat4 bone = bones[aBones.x] * aWeights.x + bones[aBones.y] * aWeights.y + bones[aBones.z] * aWeights.z + bones[aBones.w] * aWeights.w;
    vec4 p = model * bone * vec4(aPosition, 1.0);
    if (int(aLayer + 0.5) == 1){
        // strands bend towards their tips, not all of them at the same time
        float bend = aUv.y * aUv.y, own = sin(aPosition.z * 23.0 + aPosition.x * 31.0) * 0.5 + 0.5;
        vec3 wind = vec3(sin(time * 1.9 + aPosition.z * 7.0 + aPosition.y * 4.0), 0.3 * sin(time * 2.7 + aPosition.z * 13.0), sin(time * 1.3 + aPosition.y * 6.0)) * 0.014;
        p.xyz += mat3(model) * (hairPush * (0.55 + 0.75 * own) + wind) * bend;
    }
    local = aPosition;
    world = p.xyz;
    normal = mat3(model) * mat3(bone) * aNormal;
    uv = aUv;
    layer = int(aLayer + 0.5);
    gl_ClipDistance[0] = dot(p, planeNorm);
    gl_Position = proj * view * p;
}
