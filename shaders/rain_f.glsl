#version 430 core

in vec3 light;
in float alpha;
in vec2 uv;
in vec3 ndc;

uniform sampler2D depthTexture; // of the scene, the rain is drawn on top of the finished picture
uniform float amount;
uniform float fade;
uniform bool splashes;

out vec4 col;

void main(){
    if (!splashes && gl_FragCoord.z > textureLod(depthTexture, ndc.xy * 0.5 + 0.5, 0.0).r) discard;
    float shape;
    if (splashes){ // some droplets that jump away. ndc.x is the age here
        float age = ndc.x;
        shape = 0.8 * exp(-(uv.x * uv.x * 14.0 + uv.y * uv.y * 60.0)) * (1.0 - age);
        for (int i = 0; i < 4; ++i){
            float side = (float(i) - 1.5) / 1.5 + 0.35 * sin(ndc.y * 40.0 + float(i) * 2.4);
            vec2 d = uv - vec2(side * age * 0.85, (1.5 + sin(ndc.y * 90.0 + float(i) * 1.7)) * 1.5 * age * (1.0 - age));
            shape += 0.9 * exp(-dot(d, d) * 70.0);
        }
    }
    else shape = exp(-uv.x * uv.x * 3.0) * smoothstep(0.0, 0.3, uv.y) * smoothstep(1.0, 0.7, uv.y);

    vec3 x = light * 0.80; // the same tone mapping as in composite.glsl
    x = clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
    col = vec4(pow(x, vec3(1.0 / 2.2)) * fade, min(alpha * amount * shape, 1.0));
}
