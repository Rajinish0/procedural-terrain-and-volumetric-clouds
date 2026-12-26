#version 430 core

#include "foliage.glsl"

in vec3 place;
in vec3 normal;
in float light;
in vec3 look;

uniform int kind;
uniform vec3 toCamera;

layout (location = 0) out vec4 normalOut;
layout (location = 1) out vec4 lookOut;

void main(){
    vec3 flat_ = cross(dFdx(place), dFdy(place));
    Foliage f = foliageAt(look, kind, abs(dot(normalize(flat_ + 1e-12), toCamera)));
    if (!f.there) discard;
    normalOut = vec4(normalize(normal) * 0.5 + 0.5, 1.0);
    lookOut = vec4(light, f.bright, f.color, look.z < 0.5 ? 1.0 : 0.0);
}
