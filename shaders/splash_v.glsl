#version 430 core

// Where the drops land. The depth of the picture tells where there is something they can fall on,
// so this works on the deck, on roofs and on the ground without knowing any of them.

#include "common.glsl"
#include "rain_common.glsl"

uniform sampler2D depthTexture;
uniform mat4 invViewProj;
uniform int count;

out vec3 light;
out float alpha;
out vec2 uv;
out vec3 ndc;

const float LIFE = 0.24, AREA = 26.0;

vec3 scene(vec2 p, out float depth){ // -1..1
    depth = textureLod(depthTexture, p * 0.5 + 0.5, 0.0).r;
    vec4 q = invViewProj * vec4(p, depth * 2.0 - 1.0, 1.0);
    return q.xyz / q.w;
}

void main(){
    uint id = uint(gl_VertexID / 6);
    float t = time / LIFE + random(id + 900000u).x, turn = floor(t);
    vec3 seed = random(id * 4001u + uint(turn));
    vec2 side = CORNERS[gl_VertexID % 6];
    uv = side;
    ndc = vec3(t - turn, seed.z, 0.0);
    light = vec3(0.0);
    alpha = 0.0;
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0); // nowhere

    vec3 p;
    float depth;
    if (id % 2u == 0u){
        // on the water, there they stay in their place when the boat moves on
        vec2 q = camPos.xz + (fract(seed.xy - camPos.xz / AREA) - 0.5) * AREA;
        vec4 clip = proj * view * vec4(q.x, fogBottom, q.y, 1.0);
        if (clip.w < 0.3 || max(abs(clip.x), abs(clip.y)) > clip.w) return;
        p = scene(clip.xy / clip.w, depth);
        if (abs(p.y - fogBottom) > 0.45 || distance(p.xz, q) > 1.5) return; // something else is there
    }
    else {
        vec2 q = seed.xy * 2.0 - 1.0, pixel = 2.0 / vec2(textureSize(depthTexture, 0));
        p = scene(q, depth);
        if (depth >= 1.0 || p.y < fogBottom + 0.35) return;
        float d1, d2;
        vec3 a = scene(q + vec2(2.0 * pixel.x, 0.0), d1) - p, b = scene(q + vec2(0.0, 2.0 * pixel.y), d2) - p;
        if (max(length(a), length(b)) > 0.03 * distance(p, camPos)) return; // the edge of something
        vec3 n = normalize(cross(a, b));
        if (n.y < 0.75) return; // only on what lies flat
        // as many on every square meter, no matter how large it is in the picture
        vec3 v = p - camPos;
        float facing = max(abs(dot(normalize(v), n)), 0.05);
        if (seed.z > 24.0 * dot(v, v) / (float(count) * facing)) return;
    }

    float dist = distance(p, camPos);
    if (dist > 40.0) return;
    float size = max(0.030 + 0.035 * fract(seed.z * 57.0), dist * pixelSize * 1.8);
    vec3 right = vec3(view[0][0], view[1][0], view[2][0]);
    gl_Position = proj * view * vec4(p + right * side.x * size + vec3(0.0, side.y * size * 1.3, 0.0), 1.0);
    alpha = 0.95 * smoothstep(40.0, 12.0, dist);
    light = rainLight(p);
}
