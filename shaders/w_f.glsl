#version 430 core

#include "common.glsl"
#include "waves.glsl"
#include "aurora.glsl"

in vec4 clipPos;
in vec3 worldPos;

uniform sampler2D reflectionMap; // alpha 0 where only sky would be reflected
uniform sampler2D refractionMap; // the scene without water
uniform sampler2D depthMap;      // its depth
uniform sampler2D normalMap;
uniform sampler2D noiseMap;
uniform float near;
uniform float far;
uniform float moveFac; // runs from 0 to 1 and wraps, only use whole multiples of it as offset
uniform vec3 camPos;

out vec4 fragcol;

const vec3 ABSORPTION = vec3(0.260, 0.070, 0.055);
const vec3 DEEP_COLOR = vec3(0.012, 0.075, 0.095);

float viewZ(float depth){
    return 2.0 * near * far / (far + near - (2.0 * depth - 1.0) * (far - near));
}

vec2 ripple(vec2 uv){
    return texture(normalMap, uv).rg * 2.0 - 1.0;
}

// Every cell has a drop that falls somewhere in it and makes a ring
vec2 rainRings(vec2 p){
    vec2 sum = vec2(0.0);
    for (int layer = 0; layer < 2; ++layer){
        vec2 q = p / 0.62 + float(layer) * 17.37;
        vec2 cell = floor(q);
        vec3 r = fract(vec3(cell.xyx) * vec3(0.1031, 0.1030, 0.0973));
        r += dot(r, r.yzx + 33.33);
        r = fract((r.xxy + r.yzz) * r.zyx);
        float t = time * 1.5 + r.z; // whole periods in 1000 seconds
        float n = floor(t), age = t - n;
        if (fract(r.x * 91.7 + n * 0.618) > 0.25 + 0.75 * rain) continue;
        vec2 center = 0.32 + 0.36 * fract(r.xy + n * vec2(0.7549, 0.5698));
        vec2 d = q - cell - center;
        float len = length(d) + 1e-4, front = len - 0.32 * age;
        sum += d / len * sin(front * 48.0) * exp(-front * front * 420.0) * (1.0 - age) * (1.0 - age);
    }
    return sum;
}

void main(){
    vec3 toCam = camPos - worldPos;
    float dist = length(toCam);
    vec3 V = toCam / dist;
    bool below = V.y < 0.0;

    // --- surface: world space, so the waves don't travel with the camera
    vec2 p = worldPos.xz;
    vec2 slope = ripple(p / 23.0 + moveFac * vec2(1.0, 2.0)) * 0.45
               + ripple(p.yx / 9.0 + moveFac * vec2(-4.0, 3.0)) * 0.35
               + ripple(p / 97.0 + moveFac * vec2(-1.0, 0.0)) * 0.40;
    float gust = texture(noiseMap, p / 420.0 + moveFac * vec2(1.0, 0.0)).r; // calm and windy areas
    slope *= mix(0.05, 0.17, gust) / (1.0 + dist * 0.0045);
    if (rain > 0.0){
        slope += ripple(p / 3.1 + moveFac * vec2(7.0, -9.0)) * 0.07 * rain / (1.0 + dist * 0.02);
        if (dist < 48.0) slope += rainRings(p) * 0.55 * min(rain * 2.0, 1.0) * smoothstep(48.0, 14.0, dist);
    }
    vec4 trail = wake(p);
    vec2 swell = waveSlope(p, dist) + trail.zw * 1.6;
    // the pictures of the surroundings are shifted less by long waves, otherwise they would be torn apart
    vec2 distortion = slope - swell * 0.30 / (1.0 + dist * 0.02);
    slope -= swell;
    vec3 N = normalize(vec3(slope.x, 1.0, slope.y));
    if (below) N = -N;

    // --- what is below
    vec2 screen = clipPos.xy / clipPos.w * 0.5 + 0.5;
    float rayPerZ = dist / clipPos.w;
    float straight = max(viewZ(texture(depthMap, screen).r) - clipPos.w, 0.0) * rayPerZ;
    vec2 refrUV = clamp(screen + distortion * 0.35 * saturate(straight / 8.0), 0.001, 0.999);
    float path = (viewZ(texture(depthMap, refrUV).r) - clipPos.w) * rayPerZ;
    if (path < 0.0){ // that is something in front of the water
        refrUV = screen;
        path = straight;
    }
    vec3 floorColor = texture(refractionMap, refrUV).rgb;
    vec3 through = exp(-ABSORPTION * path);
    vec3 body = dimAtNight(DEEP_COLOR) * (0.55 + 0.75 * max(sunDirection.y, 0.0));
    vec3 refracted = floorColor * through + body * (1.0 - through);

    // --- what is above
    vec3 R = reflect(-V, N);
    R.y = abs(R.y);
    vec3 reflected = skyColor(R);
    if (night > 0.0) reflected += aurora(R, 10, 0.5); // the waves hide the steps
    if (fog > 0.0){
        float rise = min(R.y * 500.0, 60.0);
        reflected = mix(fogColor(R, 0.4), reflected, exp(-fogDepth(fogBottom, fogBottom + rise, rise / max(R.y, 1e-3))));
    }
    float open = 1.0;
    if (!below){
        vec2 reflUV = clamp(vec2(screen.x, 1.0 - screen.y) + distortion * vec2(0.5, 0.9), 0.001, 0.999);
        vec4 mirror = texture(reflectionMap, reflUV);
        open = 1.0 - mirror.a;
        reflected = reflected * open + mirror.rgb;
    }

    float fresnel = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 col = mix(refracted, reflected, fresnel);

    // --- sun glitter
    float s = max(dot(R, sunDirection), 0.0);
    col += sunColor * open * (pow(s, 900.0) * 9.0 + pow(s, 90.0) * 0.35) * (0.15 + 0.85 * fresnel);

    // so does the flare
    if (flareColor.g > 0.0){
        vec3 toFlare = flarePos - worldPos;
        float f = max(dot(R, normalize(toFlare)), 0.0);
        col += flareColor * (pow(f, 500.0) * 5.0 + pow(f, 60.0) * 0.12) * (0.1 + 0.9 * fresnel);
    }

    // the lightning is a long bright line in the waves
    if (flash > 0.0){
        vec2 toStrike = normalize(strikePos.xz - p);
        float f = max(dot(normalize(R.xz + 1e-5), toStrike), 0.0);
        col += FLASH_COLOR * flash * (pow(f, 1500.0) * 0.9 + pow(f, 40.0) * 0.12) * smoothstep(1.0, 0.2, R.y) * (0.15 + 0.85 * fresnel);
    }

    // the landing light mostly bounces away from the camera
    vec3 beam = beamLight(worldPos, N);
    col += beam * vec3(0.05, 0.09, 0.10);

    // --- foam where it gets shallow
    float depth = straight * abs(V.y);
    float bubbles = texture(noiseMap, p / 11.0 + moveFac * vec2(1.0, -1.0)).r * 0.6
                  + texture(noiseMap, p.yx / 4.3 + moveFac * vec2(-2.0, 1.0)).g * 0.4;
    float shore = saturate(1.0 - depth / 2.4);
    float foam = smoothstep(0.60, 0.88, bubbles * 1.10 + shore * 0.32) * smoothstep(0.0, 0.35, shore);
    foam *= smoothstep(420.0, 120.0, dist);
    // foam behind the boat breaks up into patches while it disappears
    float churned = saturate(trail.g);
    float fine = texture(noiseMap, p / 2.3).r * 0.5 + texture(noiseMap, p.yx / 5.1).g * 0.5;
    float patches = smoothstep(0.86, 0.36, fine + 0.55 * (1.0 - churned)) * (0.55 + 0.45 * fine);
    foam = max(foam, patches * smoothstep(0.02, 0.35, churned));
    // the bubbles below the surface make the water lighter
    col = mix(col, dimAtNight(vec3(0.10, 0.27, 0.27)) * (0.5 + 0.8 * max(sunDirection.y, 0.0)), 0.55 * smoothstep(0.0, 0.6, churned) * (1.0 - fresnel));
    col = mix(col, vec3(0.78, 0.84, 0.86) * (sunColor * 0.22 + skyAmbient * 0.6 + beam), foam * 0.85);

    // no hard line where water and land meet
    col = mix(texture(refractionMap, screen).rgb, col, smoothstep(0.0, 0.30, depth));
    fragcol = vec4(col, 1.0);
}
