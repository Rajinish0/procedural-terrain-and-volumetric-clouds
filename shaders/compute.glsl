#version 430

// Marches the clouds at half resolution. composite.glsl puts them into the image.

layout (local_size_x = 16, local_size_y = 16, local_size_z = 1) in;
layout (rgba16f, binding = 0) uniform writeonly image2D cloudOutput; // light, transmittance
layout (r32f, binding = 1) uniform writeonly image2D distOutput;     // distance to the scene behind

#include "common.glsl"
#include "clouds.glsl"

uniform sampler2D depthTexture;
uniform mat4 invProjMat;
uniform mat4 invViewMat;
uniform vec3 camPos;
uniform vec3 sunDirection;
uniform float HG;

const int   STEPS    = 72;
const float MAX_DIST = 2800.0;
const float NO_HIT   = 10000.0;

const float bayer[16] = float[](0., 8., 2., 10., 12., 4., 14., 6., 3., 11., 1., 9., 15., 7., 13., 5.);

float henyeyGreenstein(float g, float mu){
    float gg = g * g;
    return (1.0 - gg) / pow(1.0 + gg - 2.0 * g * mu, 1.5);
}

// how much cloud there is between p and the sun
float opticalDepthToSun(vec3 p){
    float sum = 0.0, t = 0.0, dt = 7.0;
    for (int i = 0; i < 5; ++i){
        sum += cloudDensity(p + sunDirection * (t + dt * 0.5), false) * dt;
        t += dt;
        dt *= 1.6;
    }
    return sum * extinction();
}

void main(){
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size = imageSize(cloudOutput);
    if (px.x >= size.x || px.y >= size.y) return;

    // the farthest of the 4 covered pixels, so clouds reach right up to a ridge
    ivec2 full = px * 2;
    float depth = max(max(texelFetch(depthTexture, full, 0).r, texelFetch(depthTexture, full + ivec2(1, 0), 0).r),
                  max(texelFetch(depthTexture, full + ivec2(0, 1), 0).r, texelFetch(depthTexture, full + ivec2(1, 1), 0).r));

    vec2 ndc = (vec2(px) + 0.5) / vec2(size) * 2.0 - 1.0;
    vec4 view = invProjMat * vec4(ndc, depth * 2.0 - 1.0, 1.0);
    view.xyz /= view.w;
    float sceneDist = depth < 1.0 ? length(view.xyz) : NO_HIT;
    vec3 dir = normalize(mat3(invViewMat) * view.xyz);
    imageStore(distOutput, px, vec4(sceneDist));

    // --- part of the ray inside of the layer
    float dy = abs(dir.y) < 1e-4 ? 1e-4 : dir.y;
    float a = (cloudBottom - camPos.y) / dy, b = (cloudTop - camPos.y) / dy;
    float start = max(min(a, b), 0.0);
    float end = min(max(a, b), min(sceneDist, MAX_DIST));
    if (end <= start){
        imageStore(cloudOutput, px, vec4(0.0, 0.0, 0.0, 1.0));
        return;
    }

    float mu = dot(dir, sunDirection);
    // forward peak for the silver lining + a wide lobe
    float phase0 = mix(henyeyGreenstein(0.72, mu), henyeyGreenstein(HG, mu), 0.72);
    float phase1 = henyeyGreenstein(HG * 0.5, mu);

    float jitter = (bayer[(px.x & 3) + (px.y & 3) * 4] + 0.5) / 16.0;
    float transmittance = 1.0, distSum = 0.0, weightSum = 0.0;
    vec3 light = vec3(0.0);

    for (int i = 0; i < STEPS && transmittance > 0.02; ++i){
        // steps grow with the distance, there is more to see close to the camera
        float s = (float(i) + jitter) / float(STEPS);
        float t = start + (end - start) * s * (0.4 + 0.6 * s);
        float dt = (end - start) * (0.4 + 1.2 * s) / float(STEPS);
        vec3 p = camPos + dir * t;
        float density = cloudDensity(p, true);
        if (density <= 0.0) continue;

        // light that has scattered several times is absorbed less and has no direction left
        float od = opticalDepthToSun(p);
        float direct = phase0 * exp(-od) + phase1 * 0.50 * exp(-od * 0.35) + 0.22 * exp(-od * 0.10);
        float h = cloudHeight(p);
        vec3 ambient = mix(vec3(0.15, 0.20, 0.29), vec3(0.48, 0.59, 0.77), saturate(h * 1.3));
        vec3 radiance = SUN_COLOR * 0.42 * direct + ambient * 0.75;

        float stepT = exp(-density * extinction() * dt);
        float weight = transmittance * (1.0 - stepT);
        light += radiance * weight;
        distSum += t * weight;
        weightSum += weight;
        transmittance *= stepT;
    }

    // --- distant clouds fade into the sky
    if (weightSum > 0.0){
        float dist = distSum / weightSum;
        float haze = max(1.0 - exp(-pow(dist * 0.00075, 1.5)), smoothstep(MAX_DIST * 0.6, MAX_DIST, dist));
        light = mix(light, skyColor(dir, sunDirection) * (1.0 - transmittance), haze);
    }
    imageStore(cloudOutput, px, vec4(light, transmittance));
}
