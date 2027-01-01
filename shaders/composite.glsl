#version 430

// Final image: scene + cloud shadows + haze + sky + clouds, then tone mapping.

layout (local_size_x = 16, local_size_y = 16, local_size_z = 1) in;
layout (rgba8, binding = 0) uniform writeonly image2D imgOutput;

#include "common.glsl"
#include "clouds.glsl"
#include "mountain_shade.glsl"

uniform sampler2D sceneTexture;
uniform sampler2D depthTexture;
uniform sampler2D cloudTexture;     // half resolution
uniform sampler2D cloudDistTexture;
uniform sampler2D fogTexture;       // as large as the clouds
uniform mat4 invProjMat;
uniform mat4 invViewMat;
uniform vec3 camPos;
uniform float far;
uniform sampler2D planeShadow;      // silhouette of the airplane seen from the sun, in alpha
uniform mat4 planeShadowMat;
uniform float planeShadowSize;
uniform sampler2D planeShadowDepth; // where the airplane ends along the light, 0 outside
// the same for the people around the player, size 0 when nobody is there
uniform sampler2D crowdShadow, crowdShadowDepth;
uniform mat4 crowdShadowMat;
uniform float crowdShadowSize;
uniform vec3 lampPos[3];
uniform vec3 lampColor[3];
uniform float time;
uniform vec3 sunDisc;
uniform mat4 starRotation;
uniform vec3 beaconPos[3];      // lighthouses
uniform vec3 beaconDir[3];
uniform float beaconStrength[3];
uniform vec3 targetPos;         // see Lighting::targetPos
uniform float targetStrength;

uniform vec4 boltA[28];         // parts of a lightning, w is the brightness
uniform vec4 boltB[28];
uniform int boltParts;

const float NO_HIT = 10000.0;

/*
Averages over the 4x4 dither pattern of the ray marcher.
Samples from another distance are ignored, otherwise clouds would bleed over mountains.
*/
void upscaleClouds(ivec2 px, float dist, out vec4 clouds, out vec4 mist){
    ivec2 last = textureSize(cloudTexture, 0) - 1;
    ivec2 corner = (px - 1) / 2 - 1;
    vec4 sum = vec4(0.0), fogSum = vec4(0.0);
    float weights = 0.0;
    for (int y = 0; y < 4; ++y){
        for (int x = 0; x < 4; ++x){
            ivec2 c = clamp(corner + ivec2(x, y), ivec2(0), last);
            float d = texelFetch(cloudDistTexture, c, 0).r;
            vec2 o = abs(vec2(c) + 0.5 - (vec2(px) + 0.5) * 0.5);
            float w = max(2.2 - o.x, 0.0) * max(2.2 - o.y, 0.0) / (0.001 + max(abs(d - dist) / dist - 0.05, 0.0));
            sum += texelFetch(cloudTexture, c, 0) * w;
            if (fog > 0.0) fogSum += texelFetch(fogTexture, c, 0) * w;
            weights += w;
        }
    }
    clouds = sum / weights;
    mist = fog > 0.0 ? fogSum / weights : vec4(0.0, 0.0, 0.0, 1.0);
}

float cloudShadow(vec3 p){
    if (p.y > cloudBottom) return 1.0;
    float layer = cloudTop - cloudBottom;
    vec3 toLight = sunDirection / max(sunDirection.y, 0.12);
    float sum = 0.0;
    for (int i = 0; i < 2; ++i){
        float y = cloudBottom + layer * (0.22 + 0.25 * float(i));
        sum += cloudDensity(p + toLight * (y - p.y), false);
    }
    return exp(-sum * 1.6);
}

float shadowOf(vec3 p, mat4 toLight, float size, sampler2D silhouette, sampler2D ends){
    vec3 q = (toLight * vec4(p, 1.0)).xyz;
    float behind = q.z * size; // distance from the airplane along the light
    // almost every pixel stops here
    if (max(abs(q.x), abs(q.y)) > 1.4 || q.z < -1.0) return 1.0;

    // the airplane doesn't shadow itself, also not at its edges
    if (q.z < 1.0){
        float texel = 1.5 / float(textureSize(ends, 0).x), end = 0.0;
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x)
                end = max(end, textureLod(ends, q.xy * 0.5 + 0.5 + vec2(x, y) * texel, 0.0).r);
        if (behind < (end * 2.0 - 1.0) * size + 0.05) return 1.0;
        behind = max(behind, 0.0);
    }

    // the sun is a disc and not a point, so the edges get softer with the distance
    float radius = (0.02 + behind * 0.0047) / (2.0 * size);
    float lod = max(log2(radius * float(textureSize(silhouette, 0).x) * 0.6), 0.0);
    float sum = 0.0;
    for (int i = 0; i < 12; ++i){
        float a = float(i) * 2.39996;
        vec2 offset = vec2(cos(a), sin(a)) * sqrt((float(i) + 0.5) / 12.0) * radius;
        sum += textureLod(silhouette, q.xy * 0.5 + 0.5 + offset, lod).a;
    }
    return 1.0 - sum / 12.0;
}

float shadows(vec3 p){
    float lit = shadowOf(p, planeShadowMat, planeShadowSize, planeShadow, planeShadowDepth);
    if (crowdShadowSize > 0.0) lit = min(lit, shadowOf(p, crowdShadowMat, crowdShadowSize, crowdShadow, crowdShadowDepth));
    return lit;
}

float hash(vec3 p){
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.x + p.y) * p.z);
}

// The sky is a cube around the camera with a grid on every side, and some cells have a star
vec3 stars(vec3 dir){
    float altitude = dir.y;
    dir = mat3(starRotation) * dir;
    vec3 a = abs(dir);
    float side;
    vec2 uv;
    if (a.x > a.y && a.x > a.z){ side = dir.x > 0.0 ? 0.0 : 1.0; uv = dir.yz / a.x; }
    else if (a.y > a.z)        { side = dir.y > 0.0 ? 2.0 : 3.0; uv = dir.xz / a.y; }
    else                       { side = dir.z > 0.0 ? 4.0 : 5.0; uv = dir.xy / a.z; }

    // a broad band with dark clouds of dust in it
    float band = dot(dir, normalize(vec3(0.62, 0.36, -0.70)));
    band = exp(-band * band * 16.0);
    float dust = (textureLod(texture_clouds, dir * 0.55 + 0.3, 0.0).r - 0.70) / 0.25;
    float milky = band * (0.25 + 0.75 * saturate(dust));

    const float CELLS = 34.0;
    vec2 cell = floor(uv * CELLS);
    vec3 id = vec3(cell + 100.0, side * 17.0 + 3.0);
    float chance = hash(id);
    vec3 col = vec3(0.0);
    if (chance < 0.34 + 0.45 * milky){
        vec2 center = 0.15 + 0.7 * vec2(hash(id + 7.7), hash(id + 19.1));
        float d = length(uv * CELLS - cell - center) / CELLS;
        float magnitude = hash(id + 41.3);
        float bright = 0.05 + 1.6 * pow(magnitude, 9.0);
        float size = 0.0011 + 0.0007 * pow(magnitude, 12.0);
        float twinkle = 1.0 + 0.35 * sin(time * (2.0 + 4.0 * chance) + chance * 400.0) * (1.0 - 0.6 * saturate(altitude));
        vec3 tint = mix(vec3(1.0, 0.80, 0.62), vec3(0.72, 0.84, 1.0), hash(id + 63.9));
        col = tint * bright * twinkle * exp(-d * d / (size * size));
    }
    col += vec3(0.050, 0.056, 0.080) * milky;
    return col * smoothstep(0.02, 0.30, altitude);
}

// rgb and how much of the sky behind it is covered
vec4 moon(vec3 dir){
    vec3 center = -sunPosition;
    const float RADIUS = 0.030;
    vec3 right = normalize(cross(center, vec3(0.0, 1.0, 0.0)));
    vec2 q = vec2(dot(dir, right), dot(dir, cross(right, center))) / RADIUS;
    float r = length(q);
    if (r > 1.05 || dot(dir, center) < 0.0) return vec4(0.0);
    float spots = textureLod(texture_clouds, vec3(q * 0.10 + 0.37, 0.61), 0.0).r;
    spots = smoothstep(0.66, 0.80, spots);
    float limb = 0.80 + 0.20 * sqrt(saturate(1.0 - r * r));
    return vec4(vec3(2.70, 2.75, 2.70) * mix(0.30, 1.0, spots) * limb, smoothstep(1.03, 0.96, r));
}

// Lanterns on posts: xyz and how bright they are. The flame flickers a little
uniform vec4 lanterns[4];

float lanternPower(int i){
    float t = time * 9.0 + float(i) * 17.0;
    return lanterns[i].w * smoothstep(0.30, 0.75, night) * (0.92 + 0.05 * sin(t) + 0.05 * sin(t * 1.73 + 2.0));
}

// on the ground and everything around them, as a factor
vec3 lanternsOnSurface(vec3 p){
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 4; ++i){
        if (lanterns[i].w <= 0.0) continue;
        vec3 v = p - lanterns[i].xyz;
        float d2 = dot(v, v);
        if (d2 < 225.0) sum += lanternPower(i) * smoothstep(225.0, 25.0, d2) / (1.0 + d2 * 0.30);
    }
    return vec3(1.0, 0.50, 0.16) * sum;
}

vec3 lanternGlow(vec3 dir, float dist){
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 4; ++i){
        if (lanterns[i].w <= 0.0) continue;
        vec3 o = lanterns[i].xyz - camPos;
        float away = length(o), b = dot(dir, o);
        if (b <= 0.0 || away > dist + 0.3) continue;
        float d2 = max(dot(o, o) - b * b, 0.0);
        sum += lanternPower(i) * (0.55 * exp(-d2 / 0.012) + 0.010 / (d2 + 0.035) * smoothstep(2.25, 0.0, d2)) * exp(-away / 90.0);
    }
    return vec3(1.0, 0.56, 0.22) * sum;
}

// position lights, and the beam of the landing light in the slightly misty air
vec3 airplaneLights(vec3 dir, float dist, float noise){
    vec3 col = vec3(0.0);
    for (int i = 0; i < 3; ++i){
        vec3 toLamp = lampPos[i] - camPos;
        if (dot(toLamp, dir) <= 0.0 || length(toLamp) > dist + 0.25) continue;
        float d = length(cross(dir, toLamp)); // from the ray to the lamp
        col += lampColor[i] * (2.5 * exp(-d * d / 0.0025) + 0.0035 / (d * d + 0.012) * smoothstep(2.5, 0.0, d));
    }
    if (beamStrength > 0.0){
        const int STEPS = 20;
        float end = min(dist, 70.0), sum = 0.0;
        for (int i = 0; i < STEPS; ++i){
            vec3 v = camPos + dir * end * (float(i) + noise) / float(STEPS) - beamPos;
            float d = length(v);
            sum += smoothstep(0.970, 0.999, dot(v / d, beamDir)) / (1.0 + d * d / 90.0);
        }
        col += vec3(1.0, 0.92, 0.76) * beamStrength * sum * end / float(STEPS) * 0.0016;
    }
    return col;
}

const vec3 BEACON_COLOR = vec3(1.0, 0.90, 0.68);

// what a beam adds to the surface it hits, as a factor
float beaconOnSurface(vec3 p){
    float sum = 0.0;
    for (int i = 0; i < 3; ++i){
        if (beaconStrength[i] <= 0.0) continue;
        vec3 v = p - beaconPos[i];
        if (abs(v.y) > 40.0) continue; // the beams stay close to the height of the lamp
        float d = length(v);
        sum += beaconStrength[i] * smoothstep(0.9945, 0.9995, dot(v / d, beaconDir[i])) * exp(-d / 130.0) * smoothstep(3.0, 9.0, d);
    }
    return sum;
}

// the beams in the air. No marching: only the place where the beam is closest to the view ray counts
vec3 beacons(vec3 dir, float dist){
    float sum = 0.0;
    for (int i = 0; i < 3; ++i){
        if (beaconStrength[i] <= 0.0) continue;
        vec3 o = beaconPos[i] - camPos, axis = beaconDir[i];
        float distance = length(o);
        // the beams stay close to the height of the lamp
        float reach = min(dist, distance + 330.0), y0 = -o.y, y1 = dir.y * reach - o.y;
        if (min(y0, y1) > 32.0 || max(y0, y1) < -38.0) continue;
        float db = dot(dir, axis), od = dot(o, dir), ob = dot(o, axis);
        float s = clamp((od * db - ob) / max(1.0 - db * db, 1e-3), 0.0, 320.0);
        float t = clamp(od + s * db, 0.0, dist);
        float gap = length(dir * t - o - axis * s);
        float width = 0.35 + s * 0.030;
        float beam = exp(-gap * gap / (width * width)) / (width * sqrt(max(1.0 - db * db, 0.02)));
        sum += beaconStrength[i] * beam * exp(-s / 110.0) * smoothstep(0.0, 2.0, s) * 0.05 * (1.0 - hazeAmount(t, far));

        // looking into the lamp
        if (distance < dist + 1.5 && od > 0.0){
            float d = length(dir * od - o);
            float flash = pow(max(dot(-o / distance, axis), 0.0), 300.0);
            float size = 0.35 + distance * 0.0035;
            sum += beaconStrength[i] * (1.0 - hazeAmount(distance, far))
                 * (exp(-d * d / (size * size)) * (1.0 + 2.0 * flash) + flash * 0.12 / (1.0 + d * d / (size * size * 9.0)));
        }
    }
    return BEACON_COLOR * sum;
}

// how much of the pixel is covered by the column of light above the target
float targetColumn(vec3 dir, float dist){
    vec3 o = targetPos - camPos;
    float t = dot(o.xz, dir.xz) / max(dot(dir.xz, dir.xz), 1e-4); // closest to the axis, seen from above
    if (t <= 0.0 || t > dist) return 0.0;
    float gap = length(dir.xz * t - o.xz), y = dir.y * t - o.y;
    float width = 0.9 + t * 0.0042;
    return targetStrength * exp(-gap * gap / (width * width)) * smoothstep(0.0, 8.0, y) * smoothstep(120.0, 20.0, y);
}

// the light of the flare itself
vec3 flare(vec3 dir, float dist){
    vec3 o = flarePos - camPos;
    float distance = length(o), along = dot(o, dir);
    if (along <= 0.0 || distance > dist + 1.0) return vec3(0.0);
    float size = 0.22 + distance * 0.0035;
    float d = length(cross(dir, o)) / size;
    return flareColor * (4.0 * exp(-d * d) + 0.35 / (1.0 + d * d * 0.35) * smoothstep(40.0, 0.0, d));
}

vec3 bolt(vec3 dir, float dist){
    float sum = 0.0;
    for (int i = 0; i < boltParts; ++i){
        vec3 a = boltA[i].xyz - camPos, u = boltB[i].xyz - boltA[i].xyz;
        float ud = dot(u, dir), ad = dot(a, dir);
        float s = saturate((ud * ad - dot(a, u)) / max(dot(u, u) - ud * ud, 1e-3)); // closest to the ray
        vec3 q = a + u * s;
        float t = dot(q, dir);
        if (t <= 0.0 || t > dist + 2.0) continue;
        float d = length(q - dir * t) / (0.12 + t * 0.0011), bright = mix(boltA[i].w, boltB[i].w, s);
        sum = max(sum, bright * (14.0 * exp(-d * d / max(bright, 0.3)) + 0.55 / (1.0 + d * d * 0.02)));
    }
    return FLASH_COLOR * sum * min(flash * 1.3, 1.0);
}

// Further away rain and snow are a veil that moves in curtains
float veil(vec3 dir, float dist, vec3 way){ // way: whole numbers, the time starts again after 1000 seconds
    float sum = 0.0;
    for (int i = 0; i < 2; ++i){
        float d = i == 0 ? 55.0 : 150.0;
        vec3 p = camPos + dir * d;
        float n = textureLod(texture_clouds, vec3(p.x, p.y * 0.25, p.z) / 210.0 + way * time / 1000.0, 0.0).r;
        sum += smoothstep(0.70, 0.92, n) * smoothstep(d * 0.5, d * 1.3, dist);
    }
    return sum;
}

// the rain has fine lines in it
float rainVeil(vec3 dir, float dist){
    vec2 q = vec2(atan(dir.x, dir.z) / 6.2831853 * 26.0, dir.y * 1.1);
    float lines = textureLod(texture_clouds, vec3(q.x, q.y + 420.0 * time / 1000.0, 0.37), 0.0).b - 0.5;
    return rain * (0.17 * veil(dir, dist, vec3(-11.0, 45.0, 8.0)) + 0.16 * lines * smoothstep(15.0, 60.0, dist) * (1.0 - abs(dir.y)));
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
        float lit = mix(1.0, cloudShadow(p) * shadows(p), lightStrength);
        // these are shadows of the sun or moon, the landing light shines into them
        float beam = beamLight(p, normalize(beamPos - p)).g * 0.7;
        lit = mix(lit, 1.0, beam / (beam + sunColor.g * 0.5 + skyAmbient.g));
        col *= mix(vec3(0.42, 0.47, 0.56), vec3(1.0), lit);
        if (night > 0.0) col *= 1.0 + 2.5 * BEACON_COLOR * beaconOnSurface(p);
        if (night > 0.3) col *= 1.0 + 8.0 * lanternsOnSurface(p);
        if (flareColor.g > 0.0){
            vec3 v = p - flarePos;
            col *= 1.0 + flareColor * (0.10 + 1.5 * night) / (1.0 + dot(v, v) / 1100.0);
        }
        if (flash > 0.0){
            vec3 v = p - strikePos;
            col *= 1.0 + FLASH_COLOR * flash * (1.1 + 5.0 * night) / (1.0 + dot(v, v) / 90000.0);
        }
        col = applyHaze(col, camPos, p, far, sunInAir(camPos, p));
    }
    else {
        dist = NO_HIT;
        col = skyColor(dir);
        col += sunDisc * (1.0 - storm) * 6.0 * smoothstep(0.99945, 0.99975, dot(dir, sunPosition)) * smoothstep(-0.05, -0.02, dir.y);
        if (night > 0.0){
            float visible = smoothstep(0.35, 1.0, night) * (1.0 - storm);
            vec4 m = moon(dir) * visible;
            col += stars(dir) * visible * (1.0 - m.a);
            col = mix(col, m.rgb, m.a);
        }
    }

    float noise = fract(52.9829189 * fract(dot(vec2(px), vec2(0.06711056, 0.00583715))));
    vec4 clouds, mist;
    upscaleClouds(px, dist, clouds, mist);
    bool aboveClouds = camPos.y > cloudBottom; // otherwise the fog is in front of them
    if (aboveClouds) col = col * mist.a + mist.rgb;
    // the ray marcher stops at 2 %, but the moon must not shine through a thick cloud
    col = col * saturate((clouds.a - 0.025) / 0.975) + clouds.rgb;
    if (!aboveClouds) col = col * mist.a + mist.rgb;

    if (rain > 0.0) col = mix(col, hazeColor(dir) * 1.12, rainVeil(dir, dist));
    if (snowfall > 0.0) col = mix(col, hazeColor(dir) * 1.15, 0.26 * snowfall * veil(dir, dist, vec3(-8.0, 9.0, 6.0)));

    if (targetStrength > 0.0)
        col = mix(col, vec3(0.10, 0.45, 1.10) * (0.35 + 0.65 * (1.0 - night)), 0.6 * targetColumn(dir, dist));
    // from above, the clouds are in front of the lightning
    if (boltParts > 0 && flash > 0.0) col += bolt(dir, dist) * (aboveClouds ? clouds.a : 1.0) * (1.0 - 0.6 * hazeAmount(distance(strikePos, camPos), far));
    if (night > 0.0 || storm > 0.0)
        col += airplaneLights(dir, dist, noise) + beacons(dir, dist);

    if (night > 0.3) col += lanternGlow(dir, dist);
    if (flareColor.g > 0.0) col += flare(dir, dist) * (1.0 - hazeAmount(distance(flarePos, camPos), far));

    col = pow(toneMap(col * 0.80), vec3(1.0 / 2.2));
    // less than one step of 8 bit noise, prevents bands in the sky
    col += (noise - 0.5) / 255.0;
    imageStore(imgOutput, px, vec4(col, 1.0));
}
