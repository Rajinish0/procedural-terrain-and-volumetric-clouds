#version 430 core

// see Birds::createMesh and Birds::Instance

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec4 aColor;       // and 1 for the wings
layout (location = 2) in vec4 positionSize;
layout (location = 3) in vec4 directionBank;
layout (location = 4) in vec3 wings;        // phase, flapping, kind

uniform mat4 view;
uniform mat4 proj;
uniform vec4 planeNorm;
uniform vec3 camPos;

out vec3 fromCam;
flat out vec3 albedo;
flat out float wing;

const float WRIST = 0.45;

void main(){
    float dist = distance(positionSize.xyz, camPos);
    // far away the wings would be thinner than a pixel and flicker
    float thick = 1.0 + 1.2 * smoothstep(30.0, 250.0, dist);
    vec3 p = aPos * vec3(1.0, thick, thick);
    float size = positionSize.w * (1.0 + 0.5 * smoothstep(40.0, 220.0, dist));

    float beat = sin(wings.x), late = sin(wings.x - 1.1);
    if (aColor.a > 0.5){
        // gliding: raised up to the wrist, then slightly down
        float inner = 0.20 + wings.y * 0.62 * beat;
        float outer = inner - 0.34 + wings.y * 0.50 * late;
        float s = abs(p.x);
        vec2 q = min(s, WRIST) * vec2(cos(inner), sin(inner)) + max(s - WRIST, 0.0) * vec2(cos(outer), sin(outer));
        float a = s > WRIST ? outer : inner;
        q += p.y * vec2(-sin(a), cos(a));
        p.xy = vec2(q.x * sign(p.x), q.y);
    }
    p.y -= wings.y * 0.07 * beat; // the body goes up when the wings go down

    vec3 forward = normalize(directionBank.xyz);
    vec3 right = normalize(cross(forward, vec3(0.0, 1.0, 0.0)));
    vec3 up = cross(right, forward);
    float c = cos(directionBank.w), s = sin(directionBank.w);
    vec3 r = right * c - up * s, u = up * c + right * s;
    vec3 offset = (r * p.x + u * p.y - forward * p.z) * size;

    fromCam = positionSize.xyz - camPos + offset;
    albedo = mix(aColor.rgb, vec3(0.022, 0.022, 0.028), wings.z);
    wing = aColor.a;
    vec4 world = vec4(positionSize.xyz + offset, 1.0);
    gl_ClipDistance[0] = dot(world, planeNorm);
    gl_Position = proj * view * world;
}
