#version 430 core

#include "common.glsl"
#include "village.glsl"

in vec3 local;
in vec3 world;
in vec3 normal;
in vec3 color;

uniform vec3 camPos;
uniform float sunlit; // 0 in the shadow of the mountains
uniform float whale;
uniform bool haze;    // only for the reflection

out vec4 fragcol;

float hash(vec3 p){
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

float noise(vec3 p){
    vec3 i = floor(p), f = p - i;
    f = f * f * (3.0 - 2.0 * f);
    vec2 e = vec2(0.0, 1.0);
    return mix(mix(mix(hash(i), hash(i + e.yxx), f.x), mix(hash(i + e.xyx), hash(i + e.yyx), f.x), f.y),
               mix(mix(hash(i + e.xxy), hash(i + e.yxy), f.x), mix(hash(i + e.xyy), hash(i + e.yyy), f.x), f.y), f.z);
}

void main(){
    vec3 toFrag = world - camPos;
    vec3 V = -normalize(toFrag);
    vec3 N = normalize(normal);
    if (dot(N, V) < 0.0) N = -N;

    vec3 albedo = color;
    vec3 seen = vec3(abs(local.x), local.yz);
    if (whale > 0.5){
        // folds along the throat, scars and barnacles
        float light = smoothstep(0.1, 0.35, color.g);
        float fold = abs(fract(atan(local.x, -local.y) * 7.0) - 0.5) * 2.0;
        albedo *= 1.0 - 0.55 * light * smoothstep(0.45, 0.1, fold) * smoothstep(0.50, 0.42, local.z) * step(abs(local.x), 0.12);
        albedo *= 0.75 + 0.5 * noise(seen * vec3(40.0, 40.0, 26.0));
        albedo += 0.10 * smoothstep(0.80, 0.92, noise(seen * 130.0)) * smoothstep(0.35, 0.05, local.z);
        // the eye
        albedo *= smoothstep(0.004, 0.007, length(seen.yz - vec2(-0.028, 0.165)));
    }
    else {
        albedo *= 0.92 + 0.16 * noise(seen * 30.0);
        albedo *= mix(0.15, 1.0, smoothstep(0.005, 0.009, length(seen.yz - vec2(-0.004, 0.155))));
    }

    float sun = max(dot(N, sunDirection), 0.0) * sunlit;
    if (sun > 0.0) sun *= villageShadow(world + N * 0.1);
    vec3 light = sunColor * sun + skyAmbient * (0.70 + 0.30 * N.y);
    light += dimAtNight(vec3(0.08, 0.13, 0.14)) * (0.5 - 0.5 * N.y); // from the water
    light += beamLight(world, N);
    vec3 col = albedo * light;

    // wet skin
    vec3 R = reflect(-V, N);
    float fresnel = 0.035 + 0.75 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    col += fresnel * skyColor(vec3(R.x, abs(R.y), R.z));
    col += sunColor * sunlit * step(0.0, dot(N, sunDirection)) * pow(max(dot(R, sunDirection), 0.0), 60.0) * 0.45;

    if (haze) col = reflectedFog(col, world, camPos);
    fragcol = vec4(col, 0.0); // tells the water that this is no shore, see w_f.glsl
}
