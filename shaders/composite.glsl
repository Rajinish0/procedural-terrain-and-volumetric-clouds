#version 430

// Final image: scene + cloud shadows + haze + sky + clouds, then tone mapping.

layout (local_size_x = 16, local_size_y = 16, local_size_z = 1) in;
layout (rgba8, binding = 0) uniform writeonly image2D imgOutput;

#include "common.glsl"
#include "clouds.glsl"

uniform sampler2D sceneTexture;
uniform sampler2D depthTexture;
uniform sampler2D cloudTexture;     // half resolution
uniform sampler2D cloudDistTexture;
uniform mat4 invProjMat;
uniform mat4 invViewMat;
uniform vec3 camPos;
uniform vec3 sunDirection;
uniform float far;
uniform sampler2D planeShadow;      // silhouette of the airplane seen from the sun, in alpha
uniform mat4 planeShadowMat;
uniform float planeShadowSize;

const float NO_HIT = 10000.0;

/*
Averages over the 4x4 dither pattern of the ray marcher.
Samples from another distance are ignored, otherwise clouds would bleed over mountains.
*/
vec4 upscaleClouds(ivec2 px, float dist){
    ivec2 last = textureSize(cloudTexture, 0) - 1;
    ivec2 corner = (px - 1) / 2 - 1;
    vec4 sum = vec4(0.0);
    float weights = 0.0;
    for (int y = 0; y < 4; ++y){
        for (int x = 0; x < 4; ++x){
            ivec2 c = clamp(corner + ivec2(x, y), ivec2(0), last);
            float d = texelFetch(cloudDistTexture, c, 0).r;
            vec2 o = abs(vec2(c) + 0.5 - (vec2(px) + 0.5) * 0.5);
            float w = max(2.2 - o.x, 0.0) * max(2.2 - o.y, 0.0) / (0.001 + max(abs(d - dist) / dist - 0.05, 0.0));
            sum += texelFetch(cloudTexture, c, 0) * w;
            weights += w;
        }
    }
    return sum / weights;
}

float cloudShadow(vec3 p){
    if (p.y > cloudBottom) return 1.0;
    float layer = cloudTop - cloudBottom;
    float sum = 0.0;
    for (int i = 0; i < 2; ++i){
        float y = cloudBottom + layer * (0.22 + 0.25 * float(i));
        sum += cloudDensity(p + sunDirection * (y - p.y) / sunDirection.y, false);
    }
    return exp(-sum * 1.6);
}

float airplaneShadow(vec3 p){
    vec3 q = (planeShadowMat * vec4(p, 1.0)).xyz;
    float behind = q.z * planeShadowSize; // distance from the airplane along the light
    // almost every pixel stops here. The airplane doesn't shadow itself
    if (max(abs(q.x), abs(q.y)) > 1.4 || behind < 2.8) return 1.0;

    // the sun is a disc and not a point, so the edges get softer with the distance
    float radius = (0.02 + behind * 0.0047) / (2.0 * planeShadowSize);
    float lod = max(log2(radius * float(textureSize(planeShadow, 0).x) * 0.6), 0.0);
    float sum = 0.0;
    for (int i = 0; i < 12; ++i){
        float a = float(i) * 2.39996;
        vec2 offset = vec2(cos(a), sin(a)) * sqrt((float(i) + 0.5) / 12.0) * radius;
        sum += textureLod(planeShadow, q.xy * 0.5 + 0.5 + offset, lod).a;
    }
    return 1.0 - sum / 12.0;
}

vec3 toneMap(vec3 x){ // ACES fit by Krzysztof Narkowicz
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main(){
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size = imageSize(imgOutput);
    if (px.x >= size.x || px.y >= size.y) return;

    float depth = texelFetch(depthTexture, px, 0).r;
    vec2 ndc = (vec2(px) + 0.5) / vec2(size) * 2.0 - 1.0;
    vec4 view = invProjMat * vec4(ndc, depth * 2.0 - 1.0, 1.0);
    view.xyz /= view.w;
    float dist = length(view.xyz);
    vec3 dir = mat3(invViewMat) * view.xyz / dist;

    vec3 col;
    if (depth < 1.0){
        col = texelFetch(sceneTexture, px, 0).rgb;
        vec3 p = camPos + dir * dist;
        col *= mix(vec3(0.42, 0.47, 0.56), vec3(1.0), cloudShadow(p) * airplaneShadow(p));
        col = mix(col, hazeColor(dir, sunDirection), hazeAmount(dist, far));
    }
    else {
        dist = NO_HIT;
        col = skyColor(dir, sunDirection);
        col += SUN_COLOR * 6.0 * smoothstep(0.99945, 0.99975, dot(dir, sunDirection));
    }

    vec4 clouds = upscaleClouds(px, dist);
    col = col * clouds.a + clouds.rgb;

    col = pow(toneMap(col * 0.80), vec3(1.0 / 2.2));
    // less than one step of 8 bit noise, prevents bands in the sky
    col += (fract(52.9829189 * fract(dot(vec2(px), vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0;
    imageStore(imgOutput, px, vec4(col, 1.0));
}
