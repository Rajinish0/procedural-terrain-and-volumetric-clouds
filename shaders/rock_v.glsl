#version 430 core

// see Boulders::Rock

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec4 positionSize;
layout (location = 3) in vec4 look; // turned around the three axes, seed
layout (location = 4) in vec4 horizonsA;
layout (location = 5) in vec4 horizonsB;
layout (location = 6) in vec4 horizonsC;

uniform mat4 view;
uniform mat4 proj;
uniform vec4 planeNorm;
uniform vec3 sunDirection;
uniform vec4 horizonWeights[3];

out vec3 world;
out vec3 normal;
out float low; // height above the middle / size
flat out float seed;
flat out float size;
flat out float sunlit;

mat3 turned(vec3 a){
    vec3 s = sin(a), c = cos(a);
    return mat3(c.y, 0.0, -s.y, 0.0, 1.0, 0.0, s.y, 0.0, c.y)
         * mat3(1.0, 0.0, 0.0, 0.0, c.x, s.x, 0.0, -s.x, c.x)
         * mat3(c.z, s.z, 0.0, -s.z, c.z, 0.0, 0.0, 0.0, 1.0);
}

void main(){
    // around the upright axis as it likes, but it lies on one of its flat sides
    mat3 turn = turned(vec3((look.x - 0.5) * 0.9 + 3.14159 * step(0.5, fract(look.w * 37.0)), look.y * 6.2831853, (look.z - 0.5) * 0.9));
    vec3 p = turn * aPos;
    world = positionSize.xyz + p * positionSize.w;
    normal = turn * aNormal;
    low = p.y;
    seed = look.w;
    size = positionSize.w;

    float horizon = dot(horizonsA, horizonWeights[0]) + dot(horizonsB, horizonWeights[1]) + dot(horizonsC, horizonWeights[2]);
    sunlit = smoothstep(-0.05, 0.05, asin(clamp(sunDirection.y, -1.0, 1.0)) - horizon * 1.5707963);

    gl_ClipDistance[0] = dot(vec4(world, 1.0), planeNorm);
    gl_Position = proj * view * vec4(world, 1.0);
}
