#version 430 core

#include "common.glsl"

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
    vec3 N = normalize(vec3(slope.x, 1.0, slope.y));
    if (below) N = -N;

    // --- what is below
    vec2 screen = clipPos.xy / clipPos.w * 0.5 + 0.5;
    float rayPerZ = dist / clipPos.w;
    float straight = max(viewZ(texture(depthMap, screen).r) - clipPos.w, 0.0) * rayPerZ;
    vec2 refrUV = clamp(screen + slope * 0.35 * saturate(straight / 8.0), 0.001, 0.999);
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
    float open = 1.0;
    if (!below){
        vec2 reflUV = clamp(vec2(screen.x, 1.0 - screen.y) + slope * vec2(0.5, 0.9), 0.001, 0.999);
        vec4 mirror = texture(reflectionMap, reflUV);
        open = 1.0 - mirror.a;
        reflected = reflected * open + mirror.rgb;
    }

    float fresnel = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 col = mix(refracted, reflected, fresnel);

    // --- sun glitter
    float s = max(dot(R, sunDirection), 0.0);
    col += sunColor * open * (pow(s, 900.0) * 9.0 + pow(s, 90.0) * 0.35) * (0.15 + 0.85 * fresnel);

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
    col = mix(col, vec3(0.78, 0.84, 0.86) * (sunColor * 0.22 + skyAmbient * 0.6 + beam), foam * 0.85);

    // no hard line where water and land meet
    col = mix(texture(refractionMap, screen).rgb, col, smoothstep(0.0, 0.30, depth));
    fragcol = vec4(col, 1.0);
}
