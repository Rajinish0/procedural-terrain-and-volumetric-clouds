#version 430 core

in vec3 light;
in float alpha;
in vec2 uv;
in float stretch;
in vec3 ndc;

uniform sampler2D depthTexture; // of the scene, the snow is drawn on top of the finished picture
uniform float amount;
uniform float fade;

out vec4 col;

void main(){
    if (gl_FragCoord.z > textureLod(depthTexture, ndc.xy * 0.5 + 0.5, 0.0).r) discard;
    float r = length(vec2(uv.x, max(abs(uv.y) - (stretch - 1.0), 0.0))); // round at both ends
    float shape = smoothstep(1.0, 0.25, r);
    vec3 x = light * 0.80; // the same tone mapping as in composite.glsl
    x = clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
    col = vec4(pow(x, vec3(1.0 / 2.2)) * fade, min(alpha * amount * shape, 1.0));
}
