#version 430 core

#include "common.glsl"

in vec2 at;
in vec3 world;
flat in float alpha;
flat in float mist;
flat in float seed;

out vec4 fragcol;

void main(){
    float r = length(at);
    if (r > 1.0) discard;
    float a = atan(at.y, at.x);
    float shape = mix(smoothstep(1.0, 0.5, r), pow(1.0 - r, 1.3) * (0.8 + 0.2 * sin(a * 3.0 + seed)), mist);
    vec3 light = sunColor * 0.26 + skyAmbient * 0.75 + beamLight(world, vec3(0.0, 1.0, 0.0));
    fragcol = vec4(vec3(0.80, 0.85, 0.88) * light, shape * alpha);
}
