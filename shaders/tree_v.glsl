#version 430 core

// see Trees::createMeshes and Forest::Tree

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec4 aNormalLight;
layout (location = 2) in vec4 positionHeight;
layout (location = 3) in vec4 look; // width of the crown / height, color, turned around, seed
layout (location = 4) in vec4 horizonsA;
layout (location = 5) in vec4 horizonsB;
layout (location = 6) in vec4 horizonsC;

uniform mat4 view;
uniform mat4 proj;
uniform vec4 planeNorm;
uniform vec3 camPos;
uniform float time;
uniform vec3 thinning; // starts at, ends at, what is left there. See Trees::draw
uniform float total;   // trees in this tile
uniform vec3 sunDirection;
uniform vec4 horizonWeights[3];

out vec3 world;
out vec3 normal;
out float light;       // how much of it gets there, -1 is the trunk
flat out vec2 colorSeed;
flat out float sunlit;

void main(){
    float height = positionHeight.w;
    if (thinning.y > 0.0){
        // a tree gets smaller before it disappears
        float left = 1.0 - (1.0 - thinning.z) * clamp((distance(camPos, positionHeight.xyz) - thinning.x) / (thinning.y - thinning.x), 0.0, 1.0);
        height *= smoothstep(0.0, 0.10, left - (float(gl_InstanceID) + 0.5) / total * 0.999 + 0.10 * step(0.999, left));
        height *= 1.0 + 0.28 * (1.0 - left); // the others fill the gaps
    }

    float a = look.z * 6.2831853, s = sin(a), c = cos(a);
    mat2 turn = mat2(c, s, -s, c);
    vec3 p = vec3(turn * aPos.xz * look.x, aPos.y).xzy * height;

    // wind
    float t = time * 1.3 + dot(positionHeight.xz, vec2(0.11, 0.07));
    p.xz += vec2(sin(t), 0.6 * sin(t * 0.83 + 1.7)) * 0.022 * height * aPos.y * aPos.y;

    world = positionHeight.xyz + p;
    normal = vec3(turn * aNormalLight.xz, aNormalLight.y).xzy;
    light = aNormalLight.w;
    colorSeed = look.yw;

    // are the mountains in the way? The same as in e_f.glsl
    float horizon = dot(horizonsA, horizonWeights[0]) + dot(horizonsB, horizonWeights[1]) + dot(horizonsC, horizonWeights[2]);
    sunlit = smoothstep(-0.05, 0.05, asin(clamp(sunDirection.y, -1.0, 1.0)) - horizon * 1.5707963);

    gl_ClipDistance[0] = dot(vec4(world, 1.0), planeNorm);
    gl_Position = proj * view * vec4(world, 1.0);
}
