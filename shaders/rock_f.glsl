#version 430 core

// The boulders, made of the same rock as the cliffs in terrain.glsl

#include "common.glsl"
#include "village.glsl"
#include "ground.glsl"

in vec3 world;
in vec3 normal;
in float low;
flat in float seed;
flat in float size;
flat in float sunlit;

uniform vec3 camPos;
uniform float waterHeight;
uniform bool haze; // only for the reflection

out vec4 fragcol;

void main(){
    vec3 toFrag = world - camPos;
    float dist = length(toFrag);
    vec3 V = -toFrag / dist, N = normalize(normal);
    float altitude = world.y - waterHeight;

    // from the three sides
    vec3 w = N * N;
    w *= w;
    w /= w.x + w.y + w.z;
    vec3 q = world / 2.6 + seed * vec3(3.7, 1.9, 5.3), qx = dFdx(world) / 2.6, qy = dFdy(world) / 2.6;
    vec4 chips = vec4(0.5);
    if (dist < 160.0 && !haze){
        vec4 a = textureGrad(ground, vec3(q.zy, ROCK), qx.zy, qy.zy), b = textureGrad(ground, vec3(q.xz, ROCK), qx.xz, qy.xz), c = textureGrad(ground, vec3(q.xy, ROCK), qx.xy, qy.xy);
        chips = a * w.x + b * w.y + c * w.z;
        vec2 sa = a.ba - 0.5, sb = b.ba - 0.5, sc = c.ba - 0.5;
        N = normalize(N - 0.9 * (vec3(0.0, sa.y, sa.x) * w.x + vec3(sb.x, 0.0, sb.y) * w.y + vec3(sc.x, sc.y, 0.0) * w.z));
    }
    vec4 stains = texture(noiseMap, world.xz / 9.0 + world.y / 7.0 + seed);

    vec4 medium = texture(noiseMap, world.zx / 71.0), fine = texture(noiseMap, world.xz / 13.0);
    Cover c = coverAt(texture(noiseMap, world.xz / 310.0), medium, fine, altitude, 1.0);
    vec3 albedo = rockColor(world, stains, seed) * mix(0.80, 1.15, fract(seed * 13.0));
    albedo *= max(1.0 + 2.6 * (chips.r - 0.5), 0.2);

    // moss on top, but not where the waves wash over it
    float up = N.y + (stains.g - 0.5) * 0.9 + (chips.g - 0.5) * 0.3;
    float moss = smoothstep(0.62, 0.86, up + 0.25 * c.wood) * smoothstep(1.2, 3.0, altitude) * (1.0 - c.alpine) * mix(0.45, 1.0, fract(seed * 7.0));
    albedo = mix(albedo, c.grass * (0.5 + chips.r), moss * 0.85);
    albedo = mix(albedo, vec3(0.30, 0.27, 0.12), 0.35 * smoothstep(0.62, 0.72, stains.r) * (1.0 - moss) * step(1.0, altitude)); // lichen
    albedo = mix(albedo, SNOW, c.snow * smoothstep(0.45, 0.70, up));
    float splashed = smoothstep(0.75, 0.15, altitude + (stains.r - 0.5) * 0.5);
    albedo = mix(albedo, vec3(0.030, 0.036, 0.022), splashed * 0.72);
    albedo *= 1.0 - 0.30 * wet;

    float open = mix(0.45, 1.0, smoothstep(-0.55, 0.25, low)); // darker where it touches the ground
    float sun = max(dot(N, sunDirection), 0.0) * sunlit;
    if (sun > 0.0 && !haze) sun *= villageShadow(world + normalize(normal) * (0.2 + 0.12 * size) + sunDirection * (0.15 + 0.35 * size));
    vec3 col = albedo * (sunColor * sun + skyAmbient * (0.55 + 0.45 * N.y) * open
                         + fromGround(vec3(0.16, 0.13, 0.09), altitude) * max(0.0, 0.6 - 0.6 * dot(N, sunDirection) * lightStrength) * open + beamLight(world, N));
    col += splashed * (1.0 - wet) * skyColor(reflect(-V, N)) * 0.04;

    if (haze) col = mix(reflectedFog(col, world, camPos), hazeColor(-V), hazeAmount(dist, 900.0));
    fragcol = vec4(col, 1.0);
}
