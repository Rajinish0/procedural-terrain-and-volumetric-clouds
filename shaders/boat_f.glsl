#version 430 core

#include "common.glsl"
#include "village.glsl"

in vec3 local;
in vec3 world;
in vec3 normal;
in vec3 color;
flat in int material;

uniform vec3 camPos;
uniform mat4 model;
uniform float sunlit; // 0 in the shadow of the mountains
uniform bool haze;    // only for the reflection
uniform vec3 hullColor;
uniform vec3 trimColor;
uniform vec3 houseMin; // the wheelhouse, for its shadow on the deck
uniform vec3 houseMax;
uniform vec3 lantern;  // on the mast

out vec4 fragcol;

const int PAINT = 0, GLASS = 1, LAMP = 2, WOOD = 3, FLAG = 4, HULL = 5, DECK = 6, RUBBER = 7, TRIM = 8, SAIL = 9;

float hash(vec2 p){
    vec3 q = fract(p.xyx * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

// distance to an anchor that is about 1 high, the middle is at 0
float anchor(vec2 p){
    p.x = abs(p.x);
    float ring  = abs(length(p - vec2(0.0, 0.36)) - 0.075) - 0.025;
    float shank = max(p.x - 0.032, abs(p.y + 0.05) - 0.34);
    float stock = max(p.x - 0.17, abs(p.y - 0.20) - 0.030);
    float arms  = p.y < -0.08 ? abs(length(p - vec2(0.0, -0.08)) - 0.30) - 0.035 : length(p - vec2(0.30, -0.08)) - 0.060;
    return min(min(ring, shank), min(stock, arms));
}

// the wheelhouse is the only part that is large enough for a shadow on the rest of the boat
float wheelhouseShadow(vec3 p, vec3 l){
    vec3 inv = 1.0 / (l + vec3(1e-5));
    vec3 a = (houseMin - p) * inv, b = (houseMax - p) * inv;
    vec3 lo = min(a, b), hi = max(a, b);
    float enter = max(max(lo.x, lo.y), lo.z), leave = min(min(hi.x, hi.y), hi.z);
    return 1.0 - smoothstep(0.0, 0.12, leave - max(enter, 0.0));
}

void main(){
    vec3 toFrag = world - camPos;
    float dist = length(toFrag);
    vec3 V = -toFrag / dist;
    vec3 N = normalize(normal);
    if (dot(N, V) < 0.0) N = -N;

    vec3 albedo = color, emission = vec3(0.0);
    float gloss = 0.35;
    if (material == HULL){ // color.x: how far below the rail
        float blur = fwidth(local.y) + 0.005;
        albedo = hullColor;
        albedo = mix(albedo, vec3(0.030, 0.085, 0.19), smoothstep(0.24 + blur, 0.24 - blur, color.x));
        albedo = mix(albedo, vec3(0.62, 0.36, 0.03), smoothstep(0.02 + blur, 0.02 - blur, abs(color.x - 0.27)));
        albedo = mix(albedo, vec3(0.19, 0.030, 0.020), smoothstep(0.07 + blur, 0.07 - blur, local.y)); // below the water
        // rust and dirt run down
        float streak = hash(vec2(floor(local.z * 9.0), 3.0)) * hash(vec2(floor(local.z * 23.0), 7.0));
        albedo *= 1.0 - 0.35 * streak * smoothstep(0.2, 0.9, color.x);
        albedo *= mix(0.75, 1.0, smoothstep(0.10, 0.45, local.y)); // wet
    }
    else if (material == DECK){
        float plank = local.x / 0.16, pixel = fwidth(plank);
        float gap = smoothstep(0.10, 0.03, abs(fract(plank) - 0.5)) * smoothstep(0.6, 0.2, pixel);
        albedo *= (0.75 + 0.5 * hash(vec2(floor(plank + 0.5), floor(local.z / 1.9)))) * (1.0 - 0.6 * gap);
        gloss = 0.1;
    }
    else if (material == WOOD) albedo *= 0.8 + 0.4 * hash(floor(vec2(local.x + local.y, local.z) * 7.0));
    else if (material == TRIM) albedo = trimColor;
    else if (material == RUBBER) gloss = 0.05;
    else if (material == SAIL) gloss = 0.02;
    else if (material == GLASS){
        albedo = vec3(0.012, 0.016, 0.022);
        emission = color * 0.55 * lampsOn();
        gloss = 1.0;
    }
    else if (material == LAMP){
        albedo = color * 0.4 + 0.1;
        emission = color * 3.0 * lampsOn();
    }
    else if (material == FLAG){
        // a white anchor on dark blue. The height is 1 and the width 1.5
        vec2 q = vec2(color.x * 1.5, 1.0 - color.y);
        float blur = max(fwidth(q.x), fwidth(q.y)) * 0.7 + 0.002;
        float d = anchor((q - vec2(0.75, 0.5)) / 0.80) * 0.80;
        albedo = mix(vec3(0.010, 0.030, 0.095), vec3(0.72), smoothstep(blur, -blur, d));
        gloss = 0.0;
    }

    if (material == DECK || material == WOOD) albedo *= 1.0 - 0.42 * wet;

    // --- light
    vec3 l = transpose(mat3(model)) * sunDirection;
    float facing = dot(N, sunDirection);
    float sun = max(facing, 0.0);
    if (material == FLAG || material == SAIL) sun = max(facing, -0.6 * facing); // shines through
    if (sun > 0.0) sun *= sunlit * villageShadow(world + N * 0.1) * wheelhouseShadow(local + transpose(mat3(model)) * N * 0.06, l);

    // it is darker between the rails and next to the wheelhouse
    float open = 1.0;
    if (material != HULL && local.y < 1.0 && local.z > houseMin.z - 2.65 && local.z < houseMax.z + 2.55){
        vec2 d = max(abs(local.xz - 0.5 * (houseMin + houseMax).xz) - 0.5 * (houseMax - houseMin).xz, 0.0);
        open = 0.55 + 0.45 * smoothstep(0.35, 1.0, local.y);
        open *= 0.70 + 0.30 * smoothstep(0.0, 0.6, length(d));
    }
    if (winter > 0.0 && material != GLASS && material != LAMP && material != FLAG && material != SAIL && material != RUBBER){
        // everywhere on top, but on the deck only where nobody walks
        vec2 q = local.xz * 1.7 + 40.0, i = floor(q), f = smoothstep(0.0, 1.0, q - i);
        float drifts = mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
        float lies = material == DECK ? 0.9 * smoothstep(0.50, 0.75, drifts + 0.9 * (1.0 - open)) : 0.90;
        lies *= smoothstep(0.60, 0.85, N.y) * snowCover(world.y - fogBottom);
        albedo = mix(albedo, SNOW, lies);
        gloss *= 1.0 - lies;
    }
    vec3 light = sunColor * sun + skyAmbient * (0.65 + 0.35 * N.y) * open;
    light += dimAtNight(vec3(0.10, 0.13, 0.14)) * (0.5 - 0.5 * N.y); // from the water
    light += beamLight(world, N);
    // the lantern on the mast lights up the deck
    vec3 toLamp = lantern - local;
    light += LAMP_COLOR * lampsOn() * 1.9 * max(dot(transpose(mat3(model)) * N, normalize(toLamp)), 0.0) / (1.0 + dot(toLamp, toLamp) * 0.35)
           * wheelhouseShadow(local + toLamp * 0.03, normalize(toLamp));
    vec3 col = albedo * light + emission;

    float fresnel = 0.04 + 0.96 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 R = reflect(-V, N);
    col += gloss * fresnel * skyColor(vec3(R.x, abs(R.y), R.z)) * open;
    if (material != FLAG && material != SAIL && material != GLASS) col += wetShine(N, V) * open * 0.9;
    col += gloss * sunColor * sun * pow(max(dot(R, sunDirection), 0.0), 120.0) * 1.2;

    if (haze) col = mix(reflectedFog(col, world, camPos), hazeColor(-V), hazeAmount(dist, 900.0));
    fragcol = vec4(col, 1.0);
}
