#version 430 core

// The wreck on the beach and the home of the horses, see HomesteadModels for the materials

#include "common.glsl"
#include "village.glsl"
#include "ground.glsl"

in vec3 world;
in vec3 normal;
in vec3 color;
flat in int material;

uniform vec3 camPos;
uniform float waterHeight;
uniform float sunlit; // 0 in the shadow of the mountains
uniform bool haze;    // only for the reflection

out vec4 fragcol;

const int WOOD = 0, CANVAS = 1, IRON = 2, HAY = 3, LAMP = 4, GLASS = 5, STONES = 6, TURF = 7, WATER = 8, PRINT = 9;

void main(){
    vec3 toFrag = world - camPos;
    float dist = length(toFrag), altitude = world.y - waterHeight;

    if (material == PRINT){ // a hoof in the sand. color: place in it, how deep it is
        vec2 p = color.xy * vec2(1.0, 0.92);
        float r = length(p), blur = fwidth(r) + 0.12, inside = smoothstep(0.92 + blur, 0.92 - blur, r);
        float shoe = inside * smoothstep(0.52 - blur, 0.62, r) * smoothstep(-0.75, -0.45, p.y); // the wall of the hoof, open at the back
        float deep = color.z * (0.42 * inside + 0.34 * shoe) * smoothstep(140.0, 60.0, dist) * (1.0 - 0.8 * snowCover(altitude));
        fragcol = vec4(vec3(1.0 - deep) * mix(vec3(1.0), vec3(1.0, 0.97, 0.92), deep), 1.0);
        return;
    }

    vec3 V = -toFrag / dist, N = normalize(normal);
    if (dot(N, V) < 0.0) N = -N;
    vec3 flatN = N, albedo = color, emission = vec3(0.0);
    float gloss = 0.0, through = 0.0;
    vec4 stains = texture(noiseMap, world.xz / 7.0 + world.y / 5.0), fine = texture(noiseMap, vec2(world.x + world.z, world.y) / vec2(0.9, 1.3));

    if (material == WOOD){
        albedo *= (0.72 + 0.56 * fine.r) * (0.80 + 0.40 * stains.g);
        // the sun makes it grey, the sea green
        albedo = mix(albedo, vec3(dot(albedo, vec3(0.35, 0.45, 0.20))) * vec3(1.06, 1.02, 0.95), 0.35);
        albedo = mix(albedo, vec3(0.040, 0.052, 0.024), 0.75 * smoothstep(0.75, 0.10, altitude + (stains.r - 0.5) * 0.9));
    }
    else if (material == CANVAS){
        albedo *= 0.72 + 0.45 * stains.r;
        albedo = mix(albedo, vec3(0.17, 0.135, 0.09), 0.55 * smoothstep(0.52, 0.75, stains.b + 0.15 * fine.g));
        through = 0.55;
    }
    else if (material == IRON) gloss = 0.35;
    else if (material == HAY){
        vec4 straw = texture(ground, vec3((world.xz + world.y * vec2(0.6, 1.0)) / 1.1, GRASS));
        albedo *= 0.35 + 1.25 * straw.r;
        N = normalize(N + vec3(straw.b - 0.5, 0.0, straw.a - 0.5) * 1.0);
    }
    else if (material == STONES){
        vec3 w = flatN * flatN;
        vec4 chips = texture(ground, vec3((w.y > 0.5 ? world.xz : w.x > w.z ? world.zy : world.xy) / 1.5, ROCK));
        albedo *= 0.45 + 1.1 * chips.r;
        N = normalize(N + (chips.b - 0.5) * vec3(0.6, 0.3, 0.6));
    }
    else if (material == TURF){
        vec4 blades = texture(ground, vec3((world.xz + 0.4 * world.y) / 1.9, GRASS)), tufts = texture(ground, vec3(world.zx / 7.0, GRASS));
        albedo = mix(albedo, vec3(0.170, 0.140, 0.062), 0.55 * smoothstep(0.45, 0.70, stains.g)) * (0.30 + 1.45 * blades.r) * (0.55 + 0.9 * tufts.r);
        N = normalize(N - vec3(blades.b - 0.5, 0.0, blades.a - 0.5) * 0.8);
    }
    else if (material == WATER) gloss = 1.0;
    else if (material == GLASS){
        albedo = vec3(0.014, 0.018, 0.024);
        emission = color * 0.75 * lampsOn();
        gloss = 1.0;
    }
    else if (material == LAMP){
        albedo = color * 0.35 + 0.08;
        emission = color * 3.4 * lampsOn();
    }
    if (material == WOOD || material == CANVAS || material == HAY || material == STONES) albedo *= 1.0 - 0.40 * wet;

    // --- snow
    if (winter > 0.0 && material != GLASS && material != LAMP){
        float lies = smoothstep(0.55, 0.85, flatN.y + (stains.r - 0.5) * 0.4) * snowCover(altitude);
        albedo = mix(albedo, SNOW, lies);
        gloss *= 1.0 - lies;
        N = normalize(mix(N, flatN, 0.6 * lies));
    }

    // --- light
    float facing = dot(N, sunDirection), sun = max(facing, -through * facing) * sunlit;
    if (through == 0.0) sun *= step(-0.02, dot(flatN, sunDirection));
    if (sun > 0.0) sun *= haze ? 1.0 : villageShadow(world + flatN * 0.12 + sunDirection * 0.10);
    vec3 light = sunColor * sun + skyAmbient * (0.62 + 0.38 * N.y);
    light += fromGround(vec3(0.15, 0.13, 0.09), altitude) * max(0.0, 0.5 - 0.5 * N.y) * lightStrength;
    light += beamLight(world, N);
    vec3 col = albedo * light + emission;

    float fresnel = 0.04 + 0.96 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 R = reflect(-V, N);
    col += gloss * fresnel * skyColor(vec3(R.x, abs(R.y), R.z));
    if (material != GLASS && material != LAMP) col += wetShine(N, V) * 0.7;
    col += gloss * sunColor * sun * pow(max(dot(R, sunDirection), 0.0), 90.0);

    if (haze) col = applyHaze(reflectedFog(col, world, camPos), camPos, world, 900.0);
    fragcol = vec4(col, 1.0);
}
