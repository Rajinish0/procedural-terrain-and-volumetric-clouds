#version 430 core

layout (location =0) in vec3 aPos;
layout (location =1) in vec3 norma;
layout (location =2) in vec2 texCoord;

uniform mat4 proj;
uniform mat4 view;
uniform mat4 model;
uniform vec4 planeNorm;

uniform sampler2D heightMap; // height, normal * 0.5 + 0.5
uniform float maxHeight;

const float SKIRT_DEPTH = 6.0;

out vec2 heightCoord;
out vec2 lightCoord;
out vec3 fragpos;
flat out vec3 normalScale;

void main(){
    // the first and the last vertex lie on texel centers, not on the texture border
    vec2 size = vec2(textureSize(heightMap, 0));
    heightCoord = (texCoord * (size - 1.0) + 0.5) / size;
    lightCoord  = (texCoord * 60.0 + 0.5) / 61.0;

    float y = textureLod(heightMap, heightCoord, 0.0).r * maxHeight + aPos.y * SKIRT_DEPTH;

    // model only translates and scales, so this is its inverse transpose
    normalScale = 1.0 / vec3(model[0][0], model[1][1], model[2][2]);

    vec4 worldPos = model * vec4(aPos.x, y, aPos.z, 1.0);
    gl_ClipDistance[0] = dot(worldPos, planeNorm);
    fragpos = worldPos.xyz;
    gl_Position = proj * view * worldPos;
}
