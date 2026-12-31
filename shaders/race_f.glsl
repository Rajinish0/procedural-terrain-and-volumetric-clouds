#version 430 core

// The cars and what stands along a race track, see RaceModels

#include "common.glsl"
#include "village.glsl"

in vec3 local;
in vec3 world;
in vec3 normal;
in vec3 color;
flat in int material;

uniform vec3 camPos;
uniform float waterHeight;
uniform float sunlit;     // 0 in the shadow of the mountains
uniform bool haze;        // only for the reflection
uniform bool isCar;
uniform vec3 paint;
uniform float dirt;       // 0..1, on the car
uniform float brakeLight; // 0..1
uniform bool lampsWanted;
uniform int bars;         // of the digit that are on
uniform int redLamps, greenLamps;

out vec4 fragcol;

const int PAINT = 0, STEEL = 1, RUBBER = 2, SEAT = 3, HEADLAMP = 4, TAILLAMP = 5, WOOD = 6, HAY = 7, CLOTH = 8, CHECKER = 9, SIGNAL = 10, DIGIT = 11, ENGINE = 12, MATTE = 13;
const vec3 MUD = vec3(0.170, 0.120, 0.078);

float hash(vec2 p){
    vec3 q = fract(p.xyx * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float noise(vec2 p){
    vec2 i = floor(p), f = smoothstep(0.0, 1.0, p - i);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}

void main(){
    vec3 toFrag = world - camPos;
    float dist = length(toFrag);
    vec3 V = -toFrag / dist, N = normalize(normal);
    if (dot(N, V) < 0.0) N = -N;

    vec3 albedo = color, emission = vec3(0.0);
    float gloss = 0.0, sharp = 60.0, metal = 0.0, through = 0.0;
    float lamps = lampsWanted ? smoothstep(0.30, 0.70, max(night, storm)) : 0.0;
    if (material == PAINT){
        albedo = mix(paint, paint * 1.7 + 0.05, color.r);
        gloss = 0.55;
        sharp = 140.0;
    }
    else if (material == STEEL){ gloss = 0.35; metal = smoothstep(0.2, 0.4, albedo.r); sharp = 40.0; }
    else if (material == RUBBER) gloss = 0.03;
    else if (material == SEAT){
        gloss = 0.12;
        sharp = 18.0;
    }
    else if (material == ENGINE){ albedo *= 0.75 + 0.5 * noise(local.xz * 31.0 + local.y * 17.0); gloss = 0.15; sharp = 25.0; }
    else if (material == MATTE) albedo *= 0.85 + 0.3 * noise(local.xz * 19.0 + local.y * 13.0);
    else if (material == HEADLAMP){
        albedo = vec3(0.45, 0.45, 0.42);
        emission = color * 5.0 * lamps;
        gloss = 0.9;
        sharp = 200.0;
    }
    else if (material == TAILLAMP){
        albedo = color * 0.30 + 0.01;
        emission = color * (1.2 * lamps + 3.2 * brakeLight);
        gloss = 0.5;
    }
    else if (material == WOOD){
        float grain = noise(vec2((world.x + world.z) * 9.0, world.y * 1.3)) + 0.5 * noise(vec2((world.x - world.z) * 31.0, world.y * 3.0));
        albedo *= 0.60 + 0.55 * grain;
    }
    else if (material == HAY){ // color: brightness, a random number
        vec2 q = abs(N.y) > 0.6 ? world.xz : vec2(world.x + world.z, world.y);
        float straw = noise(q * vec2(16.0, 55.0) + color.y * 40.0) * 0.6 + noise(q * vec2(60.0, 21.0)) * 0.4;
        albedo = mix(vec3(0.26, 0.17, 0.060), vec3(0.62, 0.46, 0.19), straw) * color.r;
    }
    else if (material == CLOTH){ // color.z: orange or white
        albedo = color.z < 1.5 ? vec3(0.80, 0.21, 0.025) : vec3(0.70, 0.68, 0.62);
        through = 0.6;
    }
    else if (material == CHECKER){ // color.xy: m
        vec2 q = color.xy / 0.36;
        float blur = max(fwidth(q.x), fwidth(q.y));
        float even = mod(floor(q.x) + floor(q.y), 2.0);
        albedo = mix(vec3(0.022), vec3(0.66, 0.65, 0.61), mix(even, 0.5, smoothstep(0.4, 1.2, blur)));
        albedo *= 0.92 + 0.16 * noise(world.xz * 3.0 + world.y);
        through = 0.35;
    }
    else if (material == SIGNAL){
        int i = int(color.x + 0.5);
        bool red = i < redLamps, green = i < greenLamps;
        albedo = vec3(0.035);
        if (red) emission = vec3(5.0, 0.12, 0.04);
        if (green) emission = vec3(0.10, 3.6, 0.50);
        gloss = 0.4;
    }
    else if (material == DIGIT){
        bool on = (bars & (1 << int(color.x + 0.5))) != 0;
        albedo = vec3(0.045, 0.040, 0.034);
        if (on) emission = vec3(3.6, 1.75, 0.28);
    }

    if (isCar && emission == vec3(0.0)){
        // more of it below and behind the wheels
        float low = smoothstep(0.75, -0.45, local.y), spots = noise(local.xz * 7.0 + local.y * 5.0) * 0.6 + noise(local.zy * 23.0 + local.x * 11.0) * 0.4;
        float amount = material == RUBBER ? 0.65 * max(dirt, 0.35) : dirt * smoothstep(0.75 - 0.75 * low, 1.15 - 0.55 * low, spots + 0.55 * low);
        albedo = mix(albedo, MUD * (0.7 + 0.5 * spots) * (1.0 - 0.35 * wet), amount * 0.88);
        gloss *= 1.0 - 0.9 * amount;
        metal *= 1.0 - amount;
    }
    if (material == WOOD || material == HAY || material == CLOTH || material == CHECKER) albedo *= 1.0 - 0.35 * wet;
    if (winter > 0.0 && !isCar && material != SIGNAL && material != DIGIT && material != CLOTH && material != CHECKER)
        albedo = mix(albedo, SNOW, smoothstep(0.55, 0.85, N.y) * snowCover(world.y - waterHeight) * 0.95);

    // --- light
    float facing = dot(N, sunDirection), sun = max(facing, 0.0);
    if (through > 0.0) sun = max(facing, -through * facing); // it shines through
    if (sun > 0.0) sun *= (1.0 - underground) * sunlit * villageShadow(world + N * 0.10);
    float open = isCar ? 0.45 + 0.55 * smoothstep(-0.45, 0.55, local.y + 0.35 * N.y) : 1.0;
    vec3 ambient = skyAmbient * (0.62 + 0.38 * N.y) * open * (1.0 - underground);
    vec3 light = sunColor * sun + ambient + (1.0 - underground) * fromGround(vec3(0.16, 0.13, 0.09), world.y - waterHeight) * (0.5 - 0.5 * N.y) * 0.9;
    if (!isCar) light += beamLight(world, N);
    if (underground > 0.0) light += underground * tunnelLight(world, N);
    vec3 col = albedo * light * (1.0 - 0.7 * metal) + emission;

    vec3 R = reflect(-V, N);
    float fresnel = 0.04 + 0.96 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 mirrored = skyColor(vec3(R.x, abs(R.y), R.z)) * mix(0.35, 1.0, smoothstep(-0.25, 0.25, R.y)) * open * (1.0 - 0.9 * underground);
    col += gloss * fresnel * 0.8 * mirrored + metal * albedo * mirrored * 1.1;
    col += gloss * sunColor * sun * pow(max(dot(R, sunDirection), 0.0), sharp) * 0.8;
    if (material != CLOTH && material != CHECKER && material != HAY && material != SIGNAL && material != DIGIT) col += wetShine(N, V) * open * 0.6 * (1.0 - underground);

    if (haze) col = applyHaze(reflectedFog(col, world, camPos), camPos, world, 900.0);
    fragcol = vec4(col, 1.0);
}
