#version 430 core

// takes the pictures of the trees, see TreeModels::takePictures

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec4 aNormalLight;
layout (location = 7) in vec3 aLook;

uniform mat4 view;

out vec3 place;
out vec3 normal;
out float light;
out vec3 look;

void main(){
    place = aPos;
    normal = aNormalLight.xyz;
    light = aNormalLight.w;
    look = aLook;
    gl_Position = view * vec4(aPos, 1.0);
}
