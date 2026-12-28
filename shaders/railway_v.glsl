#version 430 core

// see RailwayModels and Railway::draw

layout (location = 0) in vec3 aPosition;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec3 aColor;
layout (location = 3) in float aMaterial;

uniform mat4 model;
uniform mat4 part; // where a wheel or rod is in the locomotive
uniform mat4 view;
uniform mat4 proj;
uniform vec4 planeNorm;
uniform vec4 lit[4];  // 0 in the shadow of the mountains, along the stretch
uniform bool isTrain;
uniform vec3 camPos;
uniform float openUntil; // a black wall hides the inside of the tunnels that are further away

out vec3 local;
out vec3 world;
out vec3 normal;
out vec3 color;
out float sunlit;
flat out int material;

void main(){
    local = (part * vec4(aPosition, 1.0)).xyz;
    vec4 p = model * vec4(local, 1.0);
    world = p.xyz;
    normal = mat3(model) * (mat3(part) * aNormal);
    color = aColor;
    material = int(aMaterial + 0.001);
    bool hidden = material == 7 && distance(camPos, (model * vec4(aColor, 1.0)).xyz) < openUntil;
    float along = clamp((aMaterial - float(material)) / 0.49, 0.0, 1.0) * 15.0;
    int i = min(int(along), 14);
    sunlit = isTrain ? lit[0].x : mix(lit[i / 4][i % 4], lit[(i + 1) / 4][(i + 1) % 4], along - float(i));
    gl_ClipDistance[0] = dot(p, planeNorm);
    gl_Position = hidden ? vec4(2.0, 2.0, 2.0, 1.0) : proj * view * p;
}
