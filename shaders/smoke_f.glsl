#version 430 core

#include "common.glsl"

in vec2 at;
in vec3 world;
in vec4 clip;
flat in vec4 look; // time, alpha, seed, sunlit
flat in float dark;
flat in float size;
flat in float dist;

uniform mat4 view;
uniform mat4 proj;
uniform vec3 camPos;
uniform sampler2D depthTexture; // of the scene, the smoke is drawn on top of the finished picture
uniform float fade;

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
    float r2 = dot(at, at);
    if (r2 > 1.0) discard;
    // soft where it touches something
    float behind = textureLod(depthTexture, clip.xy / clip.w * 0.5 + 0.5, 0.0).r * 2.0 - 1.0;
    float space = proj[3][2] / (behind + proj[2][2]) - dist;
    float soft = smoothstep(-0.3 * size, 0.5 * size, space);
    if (soft <= 0.0) discard;

    // billows that turn slowly
    float time = look.x, turn = look.z * 6.28 + time * (look.z - 0.5) * 2.5;
    vec2 q = mat2(cos(turn), sin(turn), -sin(turn), cos(turn)) * at;
    vec2 seed = vec2(look.z * 37.0, look.z * 91.0 + time * 1.2);
    float n = noise(q * 2.1 + seed) * 0.5 + noise(q * 4.7 + seed * 1.7) * 0.3 + noise(q * 10.0 + seed * 2.3) * 0.2;
    float a = smoothstep(0.05, 0.75, (1.0 - r2) * 1.25 - (1.0 - n) * mix(0.55, 0.95, time)) * look.y * soft;
    a *= mix(1.0, 1.3, winter); // the cold makes more steam
    if (a < 0.004) discard;

    // round like a ball, with the billows on it
    vec3 N = normalize(vec3(at + (n - 0.5) * q * 0.9, sqrt(1.0 - r2) + 0.15));
    N = transpose(mat3(view)) * N;
    vec3 dir = normalize(world - camPos);
    float sun = saturate(dot(N, sunDirection) * 0.65 + 0.35) + 0.5 * pow(max(dot(dir, sunDirection), 0.0), 6.0) * (1.0 - r2 * 0.5);
    vec3 light = sunColor * 0.42 * sun * look.w + skyAmbient * (0.62 + 0.28 * N.y) * (1.0 + 0.9 * night);
    light += beamLight(world, N) * 0.4;
    vec3 col = mix(vec3(0.88), vec3(0.24, 0.235, 0.235), dark * (1.0 - 0.65 * smoothstep(0.0, 0.6, time)) * (1.0 - 0.6 * night)) * (0.80 + 0.35 * n) * light;
    col += vec3(1.0, 0.36, 0.10) * 0.16 * night * dark * exp(-time * 45.0); // the glow of the fire
    col = mix(col, hazeColor(dir), hazeAmount(dist, 900.0));

    vec3 x = col * 0.80; // the same tone mapping as in composite.glsl
    x = clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
    fragcol = vec4(pow(x, vec3(1.0 / 2.2)) * fade, min(a, 1.0));
}
