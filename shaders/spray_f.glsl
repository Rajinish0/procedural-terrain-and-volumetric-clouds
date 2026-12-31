#version 430 core

#include "common.glsl"

in vec2 at;
in vec3 world;
flat in float alpha;
flat in float water;
flat in float seed;
flat in float time;
flat in vec3 toCamera;

uniform float waterHeight;
uniform float dustSunlit; // 0 when the player is in the shadow of the mountains

out vec4 fragcol;

float hash(vec2 p){
    vec3 q = fract(p.xyx * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float noise(vec2 p){
    vec2 i = floor(p), f = p - i;
    f *= f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}

void main(){
    float r = length(at);
    if (r > 1.0) discard;
    float shape, thick = 1.0;
    if (water > 4.5){ // a flame: white and blue at the pipe, then yellow and red
        vec3 hot = mix(mix(vec3(0.55, 0.65, 1.3), vec3(1.5, 0.72, 0.16), smoothstep(0.0, 0.16, time)), vec3(1.15, 0.20, 0.03), smoothstep(0.16, 0.85, time));
        fragcol = vec4(hot * (0.8 + 0.6 * (1.0 - r)), pow(1.0 - r, 0.9) * alpha);
        return;
    }
    if (water < 0.5) shape = smoothstep(1.0, 0.5, r);
    else if (water > 2.5) shape = pow(1.0 - r, 1.2) * (0.45 + 0.9 * noise(at * 2.2 + seed * 3.7)); // dust
    else if (water < 1.5) shape = pow(1.0 - r, 1.3) * (0.8 + 0.2 * sin(atan(at.y, at.x) * 3.0 + seed));
    else{
        // streaks and holes, it tears into smaller and smaller pieces
        vec2 q = at * vec2(3.6, 1.9) + seed * vec2(7.3, 3.1);
        float torn = noise(q) * 0.40 + noise(q * 2.3 + 5.0) * 0.32 + noise(q * 5.7 + 9.0) * 0.28;
        thick = torn * 1.5 + (1.0 - r * r) * 0.75 - mix(0.80, 1.35, time);
        shape = smoothstep(0.0, 0.60, thick);
        thick = saturate(thick);
    }
    // no hard line where it touches the water
    if (water > 0.5 && water < 2.5) shape *= smoothstep(-0.04, 0.12, world.y - waterHeight);
    float sun = water > 2.5 ? 0.75 * dustSunlit : 1.0;
    if (water > 3.5) sun = 0.6 * dustSunlit;
    vec3 light = sunColor * 0.26 * sun + skyAmbient * 0.75 + beamLight(world, vec3(0.0, 1.0, 0.0));
    // it shines when the sun is behind it
    light += sunColor * 0.22 * sun * sun * pow(max(dot(-toCamera, sunDirection), 0.0), 4.0);
    if (water > 3.5){
        fragcol = vec4(vec3(0.30, 0.31, 0.33) * light, shape * alpha);
        return;
    }
    if (water > 2.5){
        fragcol = vec4(mix(vec3(0.46, 0.37, 0.25), vec3(0.88, 0.92, 0.97), winter > 0.0 ? snowCover(world.y - waterHeight) : 0.0) * light, shape * alpha);
        return;
    }
    fragcol = vec4(mix(vec3(0.62, 0.71, 0.76), vec3(0.84, 0.88, 0.90), thick) * light, shape * alpha);
}
