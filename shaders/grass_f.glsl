#version 430 core

in vec3 color;
in vec2 petal;

out vec4 fragcol;

void main(){
    vec3 col = color;
    float r = length(petal);
    if (r > 0.0){
        // five petals around a yellow middle
        float angle = atan(petal.y, petal.x);
        if (r > 0.72 + 0.26 * cos(angle * 5.0)) discard;
        col = mix(vec3(dot(col, vec3(0.45))) * vec3(1.3, 0.95, 0.15), col, smoothstep(0.16, 0.26, r));
    }
    fragcol = vec4(col, 1.0);
}
