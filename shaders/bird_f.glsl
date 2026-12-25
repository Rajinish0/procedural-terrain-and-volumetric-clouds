#version 430 core

#include "common.glsl"

in vec3 fromCam;
flat in vec3 albedo;
flat in float wing;
out vec4 fcol;

uniform vec3 camPos;

void main(){
    // the triangles are flat and visible from both sides
    vec3 N = cross(dFdx(fromCam), dFdy(fromCam));
    float len = length(N);
    N = len > 1e-12 ? N / len : vec3(0.0, 1.0, 0.0);
    if (dot(N, fromCam) > 0.0) N = -N;

    float d = dot(N, sunDirection);
    // some light shines through the feathers of the wings
    vec3 light = sunColor * (max(d, 0.0) + max(-d, 0.0) * 0.35 * wing) + skyAmbient * (0.80 + 0.30 * N.y);
    light += beamLight(camPos + fromCam, N);
    fcol = vec4(albedo * light, 1.0);
}
