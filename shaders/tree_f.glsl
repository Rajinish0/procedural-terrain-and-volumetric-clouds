#version 430 core

#include "common.glsl"
#include "village.glsl"

in vec3 world;
in vec3 normal;
in float light;
flat in vec2 colorSeed;
flat in float sunlit;

uniform sampler2D noiseMap;
uniform vec3 camPos;
uniform int kind; // Forest::Kind
uniform bool detailed;
uniform bool haze; // only for the reflection

out vec4 fragcol;

void main(){
    vec3 toFrag = world - camPos;
    float dist = length(toFrag);
    vec3 V = -toFrag / dist, N = normalize(normal);
    bool trunk = light < 0.0;

    // small bunches of leaves or needles
    vec4 bunch = texture(noiseMap, (world.xz + world.y * vec2(0.83, -0.71)) / (kind == 0 ? 3.1 : 3.6) + colorSeed);

    if (detailed && !trunk && abs(dot(N, V)) < (bunch.g - 0.36) * (kind == 0 ? 1.0 : 1.7)) discard; // no smooth outlines

    vec3 albedo;
    if (kind == 0) albedo = mix(vec3(0.020, 0.043, 0.020), vec3(0.046, 0.076, 0.024), colorSeed.x);
    else {
        albedo = mix(vec3(0.052, 0.098, 0.026), vec3(0.100, 0.138, 0.032), colorSeed.x);
        albedo = mix(albedo, vec3(0.27, 0.16, 0.025), 0.65 * step(0.93, colorSeed.y)); // autumn is coming
    }
    if (trunk) albedo = kind == 0 ? vec3(0.085, 0.055, 0.036) : mix(vec3(0.50, 0.48, 0.43), vec3(0.04), step(0.63, bunch.r));
    else {
        albedo *= 0.30 + 1.4 * bunch.g;
        N = normalize(N + 1.3 * vec3(bunch.b - 0.5, 0.0, bunch.a - 0.5));
    }

    float open = trunk ? 0.4 : light;
    float sun = sunlit * (detailed || dist < 420.0 ? treeShadow(world + sunDirection * 1.1 + normal * 0.25) : 1.0);
    float facing = dot(N, sunDirection);
    float direct = max(facing * 0.85 + 0.15, 0.0) * mix(0.45, 1.0, open);
    // the sun shines through the leaves
    float through = trunk ? 0.0 : 0.35 * pow(max(dot(-V, sunDirection), 0.0), 4.0) * open;

    vec3 col = sunColor * sun * (direct + through) + skyAmbient * (0.55 + 0.45 * N.y) * open;
    col += dimAtNight(vec3(0.10, 0.11, 0.06)) * (0.5 - 0.5 * N.y) * open;
    col += beamLight(world, N);
    col *= albedo;

    if (haze) col = mix(reflectedFog(col, world, camPos), hazeColor(-V), hazeAmount(dist, 900.0));
    fragcol = vec4(col, 1.0);
}
