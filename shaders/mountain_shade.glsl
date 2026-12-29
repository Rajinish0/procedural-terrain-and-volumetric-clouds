// The shadow of the mountains in the air, see include/mountain_shade.h

uniform sampler2D mountainShade; // below this height there is no sun
uniform vec2 shadeOrigin;        // the middle of the first texel

// 0 in the shade .. 1 in the light
float sunInAir(vec3 p){
    if (shadeAmount <= 0.0) return 1.0;
    vec2 uv = ((p.xz - shadeOrigin) / 25.0 + 0.5) / 96.0;
    float lit = smoothstep(-12.0, 22.0, p.y - textureLod(mountainShade, uv, 0.0).r);
    return mix(1.0, lit, shadeAmount);
}

// the average on the way
float sunInAir(vec3 from, vec3 to){
    float sum = 0.0;
    for (int i = 0; i < 8; ++i) sum += sunInAir(mix(from, to, (float(i) + 0.5) / 8.0));
    return sum / 8.0;
}
