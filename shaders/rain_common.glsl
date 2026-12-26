// For the drops and the splashes

uniform mat4 view;
uniform mat4 proj;
uniform vec3 camPos;
uniform float time;
uniform vec3 lampPos[3];
uniform vec3 lampColor[3];

const float PIXEL = 0.00138; // size of a pixel at the distance 1
const vec2 CORNERS[6] = vec2[](vec2(-1, 0), vec2(1, 0), vec2(1, 1), vec2(-1, 0), vec2(1, 1), vec2(-1, 1));

vec3 random(uint n){
    uvec3 v = uvec3(n, n + 7919u, n + 104729u) * uvec3(1664525u, 22695477u, 1103515245u) + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return vec3(v & 0xffffffu) / 16777216.0;
}

// drops are bright because they collect the light of the whole sky, and of the lamps close to them
vec3 rainLight(vec3 p){
    vec3 light = skyHorizon * 1.05 + skyAmbient * 0.35 + vec3(0.75, 0.82, 1.0) * flash * 0.8;
    for (int i = 0; i < 3; ++i){
        vec3 v = lampPos[i] - p;
        light += lampColor[i] * 1.1 / (0.5 + dot(v, v));
    }
    return light + beamLight(p, normalize(beamPos - p)) * 0.35;
}
