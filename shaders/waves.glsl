// The surface of the water, see include/waves.h and include/wake.h

uniform vec4 waves[4];    // direction times 2 pi / length, speed, height
uniform float time;
uniform sampler2D wakeMap; // height, speed, foam
uniform vec3 wakeArea;     // corner and size, 0 without a boat

const float TWO_PI = 6.2831853;

// Waves that are too short to be seen from there fade out. The mesh needs that earlier than the light
float waveFade(vec4 wave, float dist, float nearest, float furthest){
    float len = TWO_PI / length(wave.xy);
    return smoothstep(len * furthest, len * nearest, dist);
}

float waveHeight(vec2 p, float dist){
    float sum = 0.0;
    for (int i = 0; i < 4; ++i)
        sum += waves[i].w * sin(dot(waves[i].xy, p) - waves[i].z * time) * waveFade(waves[i], dist, 3.0, 7.0);
    return sum;
}

vec2 waveSlope(vec2 p, float dist){
    vec2 sum = vec2(0.0);
    for (int i = 0; i < 4; ++i)
        sum += waves[i].xy * waves[i].w * cos(dot(waves[i].xy, p) - waves[i].z * time) * waveFade(waves[i], dist, 7.0, 20.0);
    return sum;
}

// height, foam and slope
vec4 wake(vec2 p){
    if (wakeArea.z <= 0.0) return vec4(0.0);
    vec2 uv = (p - wakeArea.xy) / wakeArea.z;
    vec2 border = min(uv, 1.0 - uv);
    float inside = smoothstep(0.0, 0.06, min(border.x, border.y));
    if (inside <= 0.0) return vec4(0.0);
    float texel = 1.0 / float(textureSize(wakeMap, 0).x);
    vec2 h = textureLod(wakeMap, uv, 0.0).rb;
    vec2 d = vec2(textureLod(wakeMap, uv + vec2(texel, 0.0), 0.0).r - textureLod(wakeMap, uv - vec2(texel, 0.0), 0.0).r,
                  textureLod(wakeMap, uv + vec2(0.0, texel), 0.0).r - textureLod(wakeMap, uv - vec2(0.0, texel), 0.0).r);
    return vec4(h, d / (2.0 * texel * wakeArea.z)) * inside;
}
