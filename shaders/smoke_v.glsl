#version 430 core

// puffs of smoke, see Smoke

layout (location = 0) in vec4 aPuff; // position, size
layout (location = 1) in vec4 aLook; // time, alpha, seed, sunlit
layout (location = 2) in float aDark;

uniform mat4 view;
uniform mat4 proj;

out vec2 at;
out vec3 world;
out vec4 clip;
flat out vec4 look;
flat out float dark;
flat out float size;
flat out float dist;

void main(){
    const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    at = corners[gl_VertexID];
    vec4 p = view * vec4(aPuff.xyz, 1.0);
    dist = -p.z;
    look = aLook;
    look.y *= smoothstep(0.5, 3.0, dist); // the camera can be in it
    dark = aDark;
    size = aPuff.w;
    p.xy += at * size;
    world = aPuff.xyz + transpose(mat3(view)) * vec3(at * size, 0.0);
    clip = gl_Position = proj * p;
}
