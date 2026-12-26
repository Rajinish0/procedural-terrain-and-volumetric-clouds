#version 430 core

// the shadow of a tree is one of its pictures too

in vec3 look;

uniform sampler2D pictureNormal;

void main(){
    if (texture(pictureNormal, look.xy).a < 0.4) discard;
}
