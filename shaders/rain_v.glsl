#version 430 core

// Drops in two boxes around the camera, a small dense one and a large one. Whoever leaves a box on
// one side comes back on the other side, so they stay where they are when the camera moves.
// There are no vertex buffers.

#include "common.glsl"
#include "rain_common.glsl"

uniform vec3 camVel;
uniform vec3 fall;    // velocity of the drops
uniform vec3 fallen;  // how far they have come until now
uniform float shutter; // time between two pictures: a line begins where it ended in the last one

out vec3 light;
out float alpha;
out vec2 uv;
out vec3 ndc;

void main(){
    uint drop = uint(gl_VertexID / 6);
    vec3 seed = random(drop), more = random(drop + 500000u);
    vec3 box = drop % 5u < 2u ? vec3(20.0, 14.0, 20.0) : vec3(60.0, 34.0, 60.0);

    // large drops are faster
    float size = more.x * more.x;
    float speed = 0.80 + 0.40 * size;
    vec3 p = (fract(seed + (fallen * vec3(1.0, speed, 1.0) - camPos) / box) - 0.5) * box; // from the camera
    vec3 world = p + camPos;
    float dist = length(p);

    vec3 streak = (fall * vec3(1.0, speed, 1.0) - camVel) * shutter;
    vec2 side = CORNERS[gl_VertexID % 6];
    uv = side;
    vec3 q = p + streak * (side.y - 0.5);

    // Most of them are thinner than a pixel. Then they are drawn wider and fainter instead.
    // The closest ones are out of focus
    float pixel = dist * pixelSize;
    float real = 0.0022 + 0.0028 * size;
    float width = max(real, pixel * 1.1) + 0.0035 * smoothstep(3.0, 0.8, dist);
    q += normalize(cross(streak, p) + 1e-5) * side.x * width;
    gl_Position = proj * view * vec4(q + camPos, 1.0);
    ndc = gl_Position.xyz / max(gl_Position.w, 1e-3);

    vec3 border = abs(p) / box;
    alpha = pow(real / width, 0.45) * (0.50 + 0.50 * size)
          * smoothstep(0.6, 1.6, dist) * smoothstep(0.5, 0.38, max(border.x, max(border.y, border.z)));
    // it comes in gusts
    alpha *= 0.62 + 0.38 * sin(world.x * 0.19 - fallen.x * 0.25 + 1.3 * sin(world.z * 0.13 - fallen.z * 0.2));
    if (world.y < fogBottom) alpha = 0.0; // in the water

    light = rainLight(world);
}
