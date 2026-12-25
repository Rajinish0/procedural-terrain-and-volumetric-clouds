// What villages do to everything around them, see Villages::bind

uniform sampler2DArray villageGround;        // light of lamps, darkness next to walls, paths
uniform vec4 villageArea[4];                 // center, size, used
uniform sampler2DArrayShadow villageShadows; // the houses seen from the sun or moon
uniform mat4 villageShadowMat[2];
uniform float villageShadowFade[2];

const vec3 LAMP_COLOR = vec3(1.0, 0.56, 0.22);

// 0: not lit .. 1: lit
float villageShadow(vec3 p){
    float lit = 1.0;
    for (int i = 0; i < 2; ++i){
        if (villageShadowFade[i] <= 0.0) continue;
        vec3 q = (villageShadowMat[i] * vec4(p, 1.0)).xyz * 0.5 + 0.5;
        if (any(lessThan(q, vec3(0.002))) || any(greaterThan(q, vec3(0.998)))) continue;
        float texel = 0.7 / float(textureSize(villageShadows, 0).x), sum = 0.0;
        for (int k = 0; k < 4; ++k){
            vec2 o = vec2(k & 1, k >> 1) * 2.0 - 1.0;
            sum += texture(villageShadows, vec4(q.xy + o * texel, float(i), q.z));
        }
        lit *= mix(1.0, sum * 0.25, villageShadowFade[i]);
    }
    return lit;
}

vec3 villageTraces(vec2 p, float pixel){
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 4; ++i){
        if (villageArea[i].w <= 0.0) continue;
        vec2 uv = (p - villageArea[i].xy) / villageArea[i].z + 0.5;
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) continue;
        float texels = pixel * float(textureSize(villageGround, 0).x) / villageArea[i].z;
        sum = max(sum, textureLod(villageGround, vec3(uv, float(i)), log2(max(texels, 1.0))).rgb);
    }
    return sum;
}

float lampsOn(){ return smoothstep(0.30, 0.75, night); }
