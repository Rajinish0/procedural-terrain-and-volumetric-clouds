#version 430 core

// Snowflakes in three boxes around the camera, they work like the drops in rain_v.glsl

#include "common.glsl"
#include "rain_common.glsl"

uniform vec3 camVel;
uniform vec3 fall;     // velocity of the flakes
uniform vec3 fallen;   // how far they have come until now
uniform float shutter; // time between two pictures

out vec3 light;
out float alpha;
out vec2 uv;           // 1 at the edge, along the way it is longer than wide
out float stretch;
out vec3 ndc;

void main(){
    uint flake = uint(gl_VertexID / 6), kind = flake % 10u;
    vec3 seed = random(flake), more = random(flake + 500000u);
    vec3 box = kind < 1u ? vec3(10.0, 8.0, 10.0) : kind < 5u ? vec3(30.0, 20.0, 30.0) : vec3(60.0, 36.0, 60.0);

    // small ones float, large ones fall faster
    float size = more.x * more.x, speed = 0.65 + 0.70 * size;
    vec3 p = fract(seed + (fallen * vec3(1.0, speed, 1.0) - camPos) / box);
    // they swing from side to side, everyone on its own
    float a = time * (0.9 + 1.1 * more.y) + more.z * 40.0;
    vec3 swing = vec3(sin(a), 0.25 * sin(a * 2.0), cos(a * 0.83 + more.y * 9.0));
    p = (p - 0.5) * box + swing * 0.32;
    float dist = length(p);
    vec3 v = p / max(dist, 1e-3);

    // a flake that passes quickly becomes a line, like in a photo
    vec3 way = (fall * vec3(1.0, speed, 1.0) - camVel) * shutter;
    way -= v * dot(way, v);
    float len = 0.35 * length(way);
    vec3 up = vec3(view[0][1], view[1][1], view[2][1]);
    vec3 along = len > 1e-4 ? normalize(way) : up;
    vec3 across = normalize(cross(along, v) + 1e-5);

    // Most of them are smaller than a pixel. Then they are drawn larger and fainter instead.
    // The closest ones are out of focus
    float real = 0.0070 + 0.0085 * size, radius = max(real, dist * pixelSize * 0.95) + 0.010 * smoothstep(2.6, 0.7, dist);
    vec2 side = CORNERS[gl_VertexID % 6] * vec2(1.0, 2.0) - vec2(0.0, 1.0);
    stretch = 1.0 + len / radius;
    uv = side * vec2(1.0, stretch);
    vec3 world = camPos + p;
    gl_Position = proj * view * vec4(world + (across * uv.x + along * uv.y) * radius, 1.0);
    ndc = gl_Position.xyz / max(gl_Position.w, 1e-3);

    vec3 border = abs(p) / box;
    alpha = pow(real / radius, 0.9) / sqrt(stretch) * (0.75 + 0.25 * size)
          * smoothstep(0.5, 1.3, dist) * smoothstep(0.5, 0.40, max(border.x, max(border.y, border.z)));
    if (world.y < fogBottom) alpha = 0.0; // in the water

    light = rainLight(world) * 1.30 + sunColor * 0.16;
}
