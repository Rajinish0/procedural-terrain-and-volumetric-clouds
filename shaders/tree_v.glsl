#version 430 core

// see TreeModels and Forest::Tree

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec4 aNormalLight;
layout (location = 2) in vec4 positionHeight;
layout (location = 3) in vec4 size; // width of the crown / height, color, turned around, seed
layout (location = 4) in vec4 horizonsA;
layout (location = 5) in vec4 horizonsB;
layout (location = 6) in vec4 horizonsC;
layout (location = 7) in vec3 aLook;

uniform mat4 view;
uniform mat4 proj;
uniform vec4 planeNorm;
uniform vec3 camPos;
uniform float time;
uniform vec3 thinning; // starts at, ends at, what is left there. See Trees::draw
uniform float total;   // trees in this tile
uniform vec3 sunDirection;
uniform vec4 horizonWeights[3];
uniform int kind;      // TreeModels::Kind
uniform bool picture;  // instead of the model
uniform bool fromSun;  // for the shadows
uniform vec2 change;   // distances between which the model turns into the picture

const float KINDS = 3.0, TURNS = 8.0, HEIGHTS = 4.0, STEP = 0.4363323, REACH = 1.25; // see TreeModels
const float TAU = 6.2831853;

out vec3 world;
out vec3 normal;
out float light;        // how much of it gets there
out vec3 look;          // place in the foliage or in the pictures, TreeModels::Material
flat out vec2 colorSeed;
flat out float sunlit;
flat out float change_; // 0: only the model, 1: only the picture
out float low;          // how far below the middle of the tree
flat out vec3 across;   // the picture is turned by the angle with this cosine and sine. Then the width of the crown

void main(){
    float height = positionHeight.w, dist = distance(camPos, positionHeight.xyz);
    if (thinning.y > 0.0){
        // a tree gets smaller before it disappears
        float left = 1.0 - (1.0 - thinning.z) * clamp((dist - thinning.x) / (thinning.y - thinning.x), 0.0, 1.0);
        height *= smoothstep(0.0, 0.10, left - (float(gl_InstanceID) + 0.5) / total * 0.999 + 0.10 * step(0.999, left));
        height *= 1.0 + 0.28 * (1.0 - left); // the others fill the gaps
    }
    change_ = change.y > 0.0 ? smoothstep(change.x, change.y, dist) : 1.0;

    float a = size.z * TAU, s = sin(a), c = cos(a), width = size.x * height;
    vec3 p;
    float up; // 0..1
    if (picture){
        vec3 to = fromSun ? sunDirection : normalize(camPos - positionHeight.xyz - vec3(0.0, 0.5 * height, 0.0));
        float flat_ = max(length(to.xz), 1e-4), above = clamp(asin(clamp(to.y, -1.0, 1.0)), 0.0, 1.5), angle = atan(to.z, to.x);
        // the closest picture. The trees don't all change at the same moment
        float row = clamp(floor(above / STEP + 0.3 + 0.4 * size.w), 0.0, HEIGHTS - 1.0);
        float turn = floor((angle - a) / TAU * TURNS + 0.3 + 0.4 * fract(size.w * 7.0));
        look = vec3((mod(turn, TURNS) + 0.5 + 0.5 * aPos.x) / TURNS, (float(kind) * HEIGHTS + row + 0.5 + 0.5 * aPos.y) / (KINDS * HEIGHTS), 1.0);
        float real = angle - turn / TURNS * TAU;
        across = vec3(cos(real), sin(real), width);
        vec3 right = vec3(to.z, 0.0, -to.x) / flat_, upwards = cross(to, right);
        float e = row * STEP;
        p = vec3(0.0, 0.5 * height, 0.0) + right * aPos.x * REACH * width + upwards * aPos.y * (0.5 * cos(e) * height + REACH * width * sin(e));
        up = 0.5 + 0.5 * aPos.y;
        normal = to;
        light = 1.0;
        if (change_ <= 0.0) p = vec3(0.0); // the model is there
    }
    else {
        mat2 turn = mat2(c, s, -s, c);
        p = vec3(turn * aPos.xz * width, aPos.y * height).xzy;
        normal = vec3(turn * aNormalLight.xz, aNormalLight.y).xzy;
        light = aNormalLight.w;
        look = aLook;
        across = vec3(1.0, 0.0, 0.0);
        up = aPos.y;
        // every branch moves a little on its own
        float flutter = time * 2.3 + dot(aPos, vec3(7.0, 11.0, 5.0)) + size.w * 40.0;
        p += normal * sin(flutter) * 0.006 * height * length(aPos.xz);
    }

    low = (0.5 - up) * height;

    // wind
    float t = time * 1.3 + dot(positionHeight.xz, vec2(0.11, 0.07));
    p.xz += vec2(sin(t), 0.6 * sin(t * 0.83 + 1.7)) * 0.022 * height * up * up;

    world = positionHeight.xyz + p;
    colorSeed = size.yw;

    // are the mountains in the way? The same as in terrain.glsl
    float horizon = dot(horizonsA, horizonWeights[0]) + dot(horizonsB, horizonWeights[1]) + dot(horizonsC, horizonWeights[2]);
    sunlit = smoothstep(-0.05, 0.05, asin(clamp(sunDirection.y, -1.0, 1.0)) - horizon * 1.5707963);

    gl_ClipDistance[0] = dot(vec4(world, 1.0), planeNorm);
    gl_Position = proj * view * vec4(world, 1.0);
}
