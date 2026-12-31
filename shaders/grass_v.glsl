#version 430 core

// Tufts of grass and flowers without any data, see Grass

#include "common.glsl"
#include "village.glsl"
#include "ground.glsl"
#include "circuit.glsl"

uniform mat4 view;
uniform mat4 proj;
uniform vec3 camPos;
uniform float waterHeight;
uniform float maxHeight;
uniform float pixelSize; // at the distance 1
uniform float time;

uniform sampler2D heightMap;
uniform sampler2D normalMap;
uniform sampler2DArray lightMap; // see terrain.glsl
uniform vec4 horizonWeights[3];
uniform vec2 chunkCenter;

uniform vec2 corner;  // of the patch
uniform float total;  // tufts or flowers in it, when it is close
uniform int vertices; // of a blade
uniform bool flowers;
uniform vec4 track;   // of the railway, a point and the direction, twice as long for a tunnel. 0 if there is none

const float PATCH = 10.0, RADIUS = 62.0, SCALE = 100.0, CELLS = 240.0; // see Grass and EndlessTerrain
const float TAU = 6.2831853;

out vec3 color;
out vec2 petal; // place in the flower, 0 for everything else

// four random numbers
vec4 random(uvec3 v){
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return vec4(v.x & 0xffffu, v.x >> 16u, v.y & 0xffffu, v.z >> 16u) / 65535.0;
}

void main(){
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0); // nowhere
    color = vec3(0.0);
    petal = vec2(0.0);

    uvec3 seed = uvec3(ivec2(corner / PATCH) + 100000, gl_InstanceID * 2 + int(flowers));
    vec4 r = random(seed);
    vec2 p = corner + r.xy * PATCH;
    float isTrack = length(track.zw);
    if (isTrack > 0.0 && abs(dot(p - track.xy, vec2(-track.w, track.z))) / isTrack < (isTrack > 1.5 ? 4.6 : 2.3 + 0.5 * r.w)) return;

    int circuit;
    if (toCircuit(p, circuit) < CIRCUIT_HALF - 0.6 + 1.5 * r.w * r.w) return;

    // --- the ground below
    vec2 uv = (p - chunkCenter) / SCALE * vec2(1.0, -1.0) + 0.5;
    vec2 texel = (uv * CELLS + 0.5) / (CELLS + 1.0);
    float ground_ = textureLod(heightMap, texel, 0.0).r * maxHeight, altitude = ground_ - waterHeight;
    float dist = distance(camPos, vec3(p.x, ground_, p.y));
    if (altitude < 0.9 || altitude > 62.0 || dist > RADIUS) return;

    // there are fewer further away. Every tuft gets smaller before it disappears, the others get wider
    float left = mix(1.0, 0.22, smoothstep(8.0, 48.0, dist));
    float size = flowers ? 1.0 : smoothstep(0.0, 0.10, left - (float(gl_InstanceID) + 0.5) / total * 0.999 + 0.10 * step(0.999, left));
    size *= smoothstep(RADIUS, RADIUS - 20.0, dist + 6.0 * r.w);
    if (size <= 0.0) return;

    vec2 slope = textureLod(normalMap, texel, 0.0).rg * 2.0 - 1.0;
    vec3 N = normalize(vec3(slope.x, sqrt(max(1.0 - dot(slope, slope), 0.0)), slope.y) * vec3(CELLS / SCALE, 1.0, CELLS / SCALE));
    if (N.y < 0.55) return;
    vec4 medium = textureLod(noiseMap, p.yx / 71.0, 0.0), fine = textureLod(noiseMap, p / 13.0, 0.0);
    Cover c = coverAt(textureLod(noiseMap, p / 310.0, 0.0), medium, fine, altitude, N.y);
    vec3 traces = villageTraces(p, 0.0);

    float steep = smoothstep(0.76, 0.50, N.y + c.breakup * 0.30 - altitude * 0.0012);
    float grassy = (1.0 - smoothstep(0.35, 0.75, c.beach)) * (1.0 - smoothstep(0.25, 0.55, steep)) * (1.0 - c.alpine) * (1.0 - (winter > 0.0 ? 0.88 : 1.0) * c.snow)
                 * (1.0 - smoothstep(0.10, 0.30, traces.b)) * (1.0 - smoothstep(0.55, 0.85, traces.g)) * mix(1.0, 0.35, c.wood);
    float clump = textureLod(noiseMap, p / 4.7, 0.0).g;
    vec4 q = random(seed + uvec3(7u, 3u, 91u));
    if (flowers) grassy *= smoothstep(0.42, 0.60, medium.g) * (1.0 - c.wood) * 0.9 * (1.0 - smoothstep(0.02, 0.25, winter)); // they grow in groups
    if (r.z > grassy) return;
    size *= min(1.0, 0.45 + 1.5 * (grassy - r.z));

    // --- light, the same as on the ground
    vec2 lightCoord = (uv * 60.0 + 0.5) / 61.0;
    vec4 last = textureLod(lightMap, vec3(lightCoord, 2.0), 0.0);
    float horizon = dot(textureLod(lightMap, vec3(lightCoord, 0.0), 0.0), horizonWeights[0])
                  + dot(textureLod(lightMap, vec3(lightCoord, 1.0), 0.0), horizonWeights[1])
                  + dot(last, horizonWeights[2]);
    vec3 root = vec3(p.x, ground_, p.y), V = (camPos - root) / dist;
    float sunlit = smoothstep(-0.05, 0.05, asin(clamp(sunDirection.y, -1.0, 1.0)) - horizon * 1.5707963);
    if (sunlit > 0.0) sunlit *= villageShadow(root + N * 0.3);
    float open = last.a * (1.0 - 0.60 * traces.g * traces.g);

    // --- shape
    float high = size * mix(0.24, 0.50, q.x) * (0.55 + 1.1 * clump) * mix(1.0, 1.35, c.dry) * mix(1.0, 0.7, c.alpine);
    if (winter > 0.0) high *= 1.0 - 0.35 * c.snow; // the snow is deep
    float t = time * 1.9 - dot(p, vec2(0.23, 0.17)), gust = textureLod(noiseMap, p / 60.0 - time * vec2(0.020, 0.013), 0.0).r;
    vec2 wind = vec2(0.8, 0.6) * (0.10 + 0.55 * gust * (1.0 + storm) + 0.10 * sin(t + q.w * 6.0));

    vec3 side = normalize(vec3(V.z, 0.0, -V.x) + vec3(1e-4, 0.0, 0.0));
    vec3 position, albedo;
    float up, through = pow(max(dot(-V, sunDirection), 0.0), 3.0); // the sun shines through them
    if (flowers){
        high = max(high * 1.2, 0.32 * size);
        vec3 head = root + vec3(wind.x * 0.4 * high, high, wind.y * 0.4 * high);
        if (gl_VertexID < 3){ // the stem
            up = gl_VertexID == 2 ? 1.0 : 0.0;
            position = mix(root, head, up) + side * (float(gl_VertexID) - 0.5) * 0.012 * (1.0 - up);
            albedo = c.grass * 1.2;
        }
        else {
            vec2 at = vec2(gl_VertexID == 4 || gl_VertexID == 5 || gl_VertexID == 7, gl_VertexID == 5 || gl_VertexID == 7 || gl_VertexID == 8) * 2.0 - 1.0;
            vec3 facing = normalize(vec3(0.0, 1.0, 0.0) + V * 0.8 + vec3(q.y - 0.5, 0.0, q.z - 0.5));
            vec3 x = normalize(cross(facing, vec3(0.3, 0.1, 1.0))), y = cross(facing, x);
            float width = max(mix(0.045, 0.085, q.w), dist * pixelSize * 1.1) * size;
            position = head + (x * at.x + y * at.y) * width;
            petal = at;
            up = 1.0;
            // one kind in each group
            float kind = fract(floor(textureLod(noiseMap, p.yx / 90.0, 0.0).g * 9.0) * 0.37 + 0.12 * step(0.8, q.y));
            albedo = (1.0 - 0.5 * night) * (kind < 0.35 ? vec3(0.78, 0.78, 0.74) : kind < 0.60 ? vec3(0.80, 0.56, 0.04) : kind < 0.80 ? vec3(0.34, 0.17, 0.58) : vec3(0.70, 0.22, 0.36));
        }
        through *= 0.3;
    }
    else {
        int blade = gl_VertexID / vertices, k = gl_VertexID - blade * vertices;
        vec4 b = random(seed + uvec3(uint(blade) * 131u + 17u, 5u, 1u));
        float angle = (float(blade) + b.x) * TAU / 6.0;
        vec2 out_ = vec2(cos(angle), sin(angle));
        high *= mix(0.55, 1.15, b.y);
        // 0, 1 at the root, 2, 3 where it bends, 4 the tip
        int which = vertices == 3 ? (k == 2 ? 4 : k) : int[9](0, 1, 2, 2, 1, 3, 2, 3, 4)[k];
        up = which < 2 ? 0.0 : which < 4 ? 0.55 : 1.0;
        float width = max(mix(0.011, 0.020, b.z) / sqrt(left), dist * pixelSize * 0.62) * size;
        vec2 lean = out_ * mix(0.25, 0.85, b.w) + wind;
        position = root + vec3(out_.x, 0.0, out_.y) * (0.03 + 0.10 * b.z);
        position += (vec3(0.0, 1.0, 0.0) * (up - 0.18 * up * up * length(lean)) + vec3(lean.x, 0.0, lean.y) * up * up) * high;
        position.y -= 0.03; // on a slope the root must not float
        if (which < 4) position += side * (which % 2 == 0 ? -1.0 : 1.0) * width * (up > 0.0 ? 0.75 : 1.0);
        N = normalize(N * 1.5 + vec3(out_.x, 0.3, out_.y) * 0.5);

        // dark between the blades, bright at the tips. From far away on average like the ground
        float contrast = smoothstep(RADIUS, 12.0, dist);
        albedo = c.grass * mix(1.0, mix(0.42, 1.55, up) * mix(0.8, 1.2, q.z), 0.35 + 0.65 * contrast);
        albedo = mix(albedo, albedo * vec3(1.30, 1.10, 0.75), 0.6 * step(0.75, b.x) * contrast); // some are dry
    }

    if (winter > 0.0 && !flowers) albedo = mix(albedo, vec3(0.38, 0.30, 0.17) * mix(0.55, 1.15, up) * mix(0.8, 1.2, q.z), 0.85 * c.snow); // dry stalks in the snow
    albedo *= 1.0 - 0.30 * wet;
    float sun = max(dot(N, sunDirection), 0.0);
    color = albedo * (sunColor * sunlit * (sun + 0.55 * through * up) + skyAmbient * (0.55 + 0.45 * N.y) * open * mix(0.7, 1.0, up)
                      + fromGround(vec3(0.16, 0.13, 0.09), altitude) * max(0.0, 0.6 - 0.6 * dot(N, sunDirection) * lightStrength) * open
                      + beamLight(position, N) + LAMP_COLOR * traces.r * lampsOn() * 0.55);
    gl_Position = proj * view * vec4(position, 1.0);
}
