#version 430 core

in vec2 local;
flat in vec2 size;
flat in vec4 color;
flat in float radius; // of the corners, negative for a letter

uniform sampler2D letters;
uniform float pixel; // how large one is

out vec4 fragcol;

void main(){
    float shape;
    if (radius < 0.0) shape = texture(letters, local).r;
    else {
        vec2 q = abs(local) - size + radius;
        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
        shape = clamp(0.5 - d / pixel, 0.0, 1.0);
    }
    fragcol = vec4(color.rgb, color.a * shape);
}
