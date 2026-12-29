#version 430

// Marches the clouds at half resolution. composite.glsl puts them into the image.

layout (local_size_x = 16, local_size_y = 16, local_size_z = 1) in;
layout (rgba16f, binding = 0) uniform writeonly image2D cloudOutput; // light, transmittance
layout (r32f, binding = 1) uniform writeonly image2D distOutput;     // distance to the scene behind
layout (rgba16f, binding = 2) uniform writeonly image2D fogOutput;   // light, transmittance

#include "common.glsl"
#include "clouds.glsl"
#include "mountain_shade.glsl"

uniform sampler2D depthTexture;
uniform mat4 invProjMat;
uniform mat4 invViewMat;
uniform vec3 camPos;
uniform float HG;
uniform float far;
uniform float time;

#include "aurora.glsl"

const int   STEPS    = 72;
const float MAX_DIST = 2800.0;
const float NO_HIT   = 10000.0;
const float FINE_STEP = 12.0;
const float DETAIL_PER_STEP = 0.5; // far away the steps are longer than the details of the clouds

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

/*
Fog on the water: a thin even part, and banks with billowy tops that drift through the fjords.
Returns light and transmittance.
*/
vec4 fogBanks(vec3 dir, float dist, float noise){
    const float TOP = 30.0;
    const int FOG_STEPS = 20;
    float dy = abs(dir.y) < 1e-4 ? 1e-4 : dir.y;
    float a = (fogBottom - camPos.y) / dy, b = (fogBottom + TOP - camPos.y) / dy;
    float start = max(min(a, b), 0.0), end = min(max(a, b), min(dist, far));
    if (end <= start) return vec4(0.0, 0.0, 0.0, 1.0);

    vec3 drift = vec3(5.0, 1.0, -4.0) * time / 1000.0; // whole numbers, the time starts again after 1000 seconds
    vec3 light = vec3(0.0), background = hazeColor(dir), shaded = hazeColor(dir, 0.0);
    float transmittance = 1.0, t0 = start;
    float rare = 0.52 - 0.34 * min(fog, 1.6);
    for (int i = 0; i < FOG_STEPS && transmittance > 0.02; ++i){
        float s = float(i + 1) / float(FOG_STEPS);
        float t1 = mix(start, end, s * (0.4 + 0.6 * s));
        float t = mix(t0, t1, noise), dt = t1 - t0;
        vec3 p = camPos + dir * t;
        float h = p.y - fogBottom;

        vec4 T = textureLod(texture_clouds, p / vec3(760.0, 380.0, 760.0) + drift, 0.0);
        float top = (TOP + 4.0) * smoothstep(rare, rare + 0.60, (T.r - 0.68) / 0.27) - 7.0 * T.b;
        float under = max(top - h, 0.0);
        float bank = 0.030 * min(fog + 0.3, 1.5) * saturate(under / 13.0);

        float stepT = exp(-bank * dt - 0.35 * fogDepth(camPos.y + dir.y * t0, camPos.y + dir.y * t1, dt));
        float lit = sunInAir(p);
        light += transmittance * (1.0 - stepT) * mix(fogColor(dir, under * 0.09, lit), mix(shaded, background, lit), hazeAmount(t, far));
        transmittance *= stepT;
        t0 = t1;
    }
    return vec4(light, transmittance);
}

void main(){
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size = imageSize(cloudOutput);
    if (px.x >= size.x || px.y >= size.y) return;

    // the farthest of the 4 covered pixels, so clouds reach right up to a ridge
    ivec2 fullSize = textureSize(depthTexture, 0), a0 = px * 2, a1 = min(a0 + 1, fullSize - 1);
    float depth = max(max(texelFetch(depthTexture, a0, 0).r, texelFetch(depthTexture, ivec2(a1.x, a0.y), 0).r),
                  max(texelFetch(depthTexture, ivec2(a0.x, a1.y), 0).r, texelFetch(depthTexture, a1, 0).r));

    vec2 ndc = (vec2(px) + 0.5) * 2.0 / vec2(fullSize) * 2.0 - 1.0;
    vec4 view = invProjMat * vec4(ndc, depth * 2.0 - 1.0, 1.0);
    view.xyz /= view.w;
    float sceneDist = depth < 1.0 ? length(view.xyz) : NO_HIT;
    vec3 dir = normalize(mat3(invViewMat) * view.xyz);
    imageStore(distOutput, px, vec4(sceneDist));

    float jitter = (bayer[(px.x & 3) + (px.y & 3) * 4] + 0.5) / 16.0;
    if (fog > 0.0) imageStore(fogOutput, px, fogBanks(dir, sceneDist, jitter));

    // the northern lights are behind the clouds, and here because they are blurry anyway
    vec3 behind = night > 0.0 && sceneDist >= NO_HIT ? aurora(dir, 22, jitter) : vec3(0.0);

    // --- part of the ray inside of the layer
    float dy = abs(dir.y) < 1e-4 ? 1e-4 : dir.y;
    float a = (cloudBottom - camPos.y) / dy, b = (cloudTop - camPos.y) / dy;
    float start = max(min(a, b), 0.0);
    float end = min(max(a, b), min(sceneDist, MAX_DIST));
    if (end <= start){
        imageStore(cloudOutput, px, vec4(behind, 1.0));
        return;
    }

    float mu = dot(dir, sunDirection);
    // forward peak for the silver lining + a wide lobe
    float phase0 = mix(henyeyGreenstein(0.72, mu), henyeyGreenstein(HG, mu), 0.72);
    float phase1 = henyeyGreenstein(HG * 0.5, mu);

    float transmittance = 1.0, distSum = 0.0, weightSum = 0.0;
    float pixel = 4.0 * invProjMat[1][1] / float(size.y); // two of them, at a distance of one
    vec3 light = vec3(0.0);

    // Far away one step can be as long as a cloud is thick, and the dithering would show as grain.
    // There the surface is searched, and followed by short steps from it
    float fineEnd = -1.0, previous = start;
    int fine = 0;

    for (int i = 0, n = 0; i < STEPS && n < STEPS + 40 && transmittance > 0.02; ++n){
        float t, dt;
        if (fine > 0){
            dt = FINE_STEP;
            t = fineEnd + 0.5 * dt;
            fineEnd += dt;
            --fine;
            if (t > end) break;
        }
        else {
            // steps grow with the distance, there is more to see close to the camera
            float s = (float(i) + jitter) / float(STEPS);
            t = start + (end - start) * s * (0.4 + 0.6 * s);
            dt = (end - start) * (0.4 + 1.2 * s) / float(STEPS);
            ++i;
            if (t < fineEnd) continue;
        }
        vec3 p = camPos + dir * t;
        float width = max(t * pixel, DETAIL_PER_STEP * min(dt, 1.5 * FINE_STEP) * smoothstep(250.0, 900.0, t));
        float density = cloudDensity(p, true, width);
        if (fine == 0 && dt > 1.2 * FINE_STEP && density > 0.0 && fineEnd < previous){
            float outside = previous, inside = t;
            for (int k = 0; k < 4; ++k){
                float middle = 0.5 * (outside + inside);
                if (cloudDensity(camPos + dir * middle, true, width) > 0.0) inside = middle;
                else outside = middle;
            }
            fineEnd = inside;
            fine = 6;
            previous = t;
            continue;
        }
        previous = t;
        if (density <= 0.0) continue;

        // light that has scattered several times is absorbed less and has no direction left
        float od = opticalDepthToSun(p);
        float direct = phase0 * exp(-od) + phase1 * 0.50 * exp(-od * 0.35) + 0.22 * exp(-od * 0.10);
        float h = cloudHeight(p);
        vec3 ambient = dimAtNight(mix(vec3(0.15, 0.20, 0.29), vec3(0.48, 0.59, 0.77), saturate(h * 1.3)));
        vec3 radiance = sunColor * 0.42 * direct + ambient * 0.75;
        if (flash > 0.0){ // from the inside
            vec3 v = p - strikePos;
            radiance += FLASH_COLOR * flash * (1.6 * exp(-dot(v, v) / 9000.0) + 0.45 * exp(-length(v) / 190.0));
        }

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
        light = mix(light, skyColor(dir) * (1.0 - transmittance), haze);
    }
    light += behind * saturate((transmittance - 0.025) / 0.975);
    imageStore(cloudOutput, px, vec4(light, transmittance));
}
