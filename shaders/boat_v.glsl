#version 430 core

// see Boat::createMesh

layout (location = 0) in vec3 aPosition;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec3 aColor;
layout (location = 3) in float aMaterial;

uniform mat4 model;
uniform mat4 view;
uniform mat4 proj;
uniform vec4 planeNorm;
uniform float time;
uniform float wind; // 0..1, from the speed of the boat

out vec3 local;
out vec3 world;
out vec3 normal;
out vec3 color;
flat out int material;

void main(){
    local = aPosition;
    vec3 n = aNormal;
    if (aMaterial > 3.5 && aMaterial < 4.5){ // the flag, color.x is the distance from its pole
        float speed = 5.0 + 6.0 * wind, phase = aColor.x * 7.0 - time * speed + aColor.y;
        float slope = cos(phase) * 7.0 * 0.075 * aColor.x;
        local.x += sin(phase) * 0.075 * aColor.x;
        local.y -= aColor.x * aColor.x * 0.35 * (1.0 - wind); // hangs down without wind
        n = normalize(vec3(1.0, 0.0, -slope));
    }
    vec4 p = model * vec4(local, 1.0);
    world = p.xyz;
    normal = mat3(model) * n;
    color = aColor;
    material = int(aMaterial + 0.5);
    gl_ClipDistance[0] = dot(p, planeNorm);
    gl_Position = proj * view * p;
}
