#version 430 core

in vec2 tCoord;

out vec4 col;

uniform sampler2D texture_diffuse1;
uniform float night = 0.0;

void main(){
    vec4 sp_col = texture(texture_diffuse1, tCoord);
    if (sp_col.a < 0.1) discard;
    // black lines can't be seen at night
    float dark = 1.0 - max(sp_col.r, max(sp_col.g, sp_col.b));
    sp_col.rgb = mix(sp_col.rgb, vec3(0.62, 0.74, 0.90), dark * night);
    col = sp_col; 
    // col = vec4( .23921f, .415686f, .44705f ,1.0f);
    // col = vec4(1.0f, 0.0f, 0.0f, 1.0f);
}
