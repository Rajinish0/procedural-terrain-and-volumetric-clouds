#version 430 core

in vec2 at;
uniform float strength;
out vec4 fragcol;

void main(){
    // white with a dark edge, so it can be seen on snow too
    float r = length(at), blur = fwidth(r), white = smoothstep(0.52 + blur, 0.52 - blur, r);
    fragcol = vec4(vec3(white), strength * mix(0.45 * smoothstep(1.0, 0.55, r), 0.92, white));
}
