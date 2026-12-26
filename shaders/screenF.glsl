#version 430 core

in vec2 tCoord;

uniform sampler2D tex;
uniform float fade = 1.0; // 0 black

out vec4 fcol;

void main(){
    vec3 tCol = texture(tex, tCoord).rgb;
    fcol = vec4(tCol * fade, 1.);
}