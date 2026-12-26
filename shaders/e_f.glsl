#version 430 core

#include "common.glsl"
#include "village.glsl"

in vec2 heightCoord;
in vec2 lightCoord;
in vec3 fragpos;
flat in vec3 normalScale;

uniform sampler2D normalMap; // x and z * 0.5 + 0.5
// how high the mountains rise around this point: 11 directions from sunrise to sunset as angles
// (1 = straight up), and in the last channel how open the surroundings are
uniform sampler2DArray lightMap;
uniform vec4 horizonWeights[3];
uniform sampler2D noiseMap;
uniform vec3 camPos;
uniform float waterHeight;
uniform bool haze; // only for the reflection, the main image gets its haze in composite.glsl

out vec4 fragcol;

void main(){
    vec2 slope = texture(normalMap, heightCoord).rg * 2.0 - 1.0;
    vec3 N = normalize(vec3(slope.x, sqrt(max(1.0 - dot(slope, slope), 0.0)), slope.y) * normalScale);
    vec4 last = texture(lightMap, vec3(lightCoord, 2.0));
    float horizon = dot(texture(lightMap, vec3(lightCoord, 0.0)), horizonWeights[0])
                  + dot(texture(lightMap, vec3(lightCoord, 1.0)), horizonWeights[1])
                  + dot(last, horizonWeights[2]);
    float elevation = asin(clamp(sunDirection.y, -1.0, 1.0));
    vec2 light = vec2(smoothstep(-0.05, 0.05, elevation - horizon * 1.5707963), last.a);
    vec2 p = fragpos.xz;
    float altitude = fragpos.y - waterHeight;

    vec4 large  = texture(noiseMap, p / 310.0);
    vec4 medium = texture(noiseMap, p.yx / 71.0);
    vec4 fine   = texture(noiseMap, p / 13.0);

    // cliffs are projected from the side, from above the texture would be stretched
    vec2 side = N.xz * N.xz;
    side /= side.x + side.y + 1e-5;
    vec4 cliff = texture(noiseMap, fragpos.zy / vec2(34.0, 21.0)) * side.x
               + texture(noiseMap, fragpos.xy / vec2(34.0, 21.0)) * side.y;

    // close to the camera only, it is far below a pixel everywhere else
    float grain = texture(noiseMap, p / 2.9).g * (1.0 - side.x * 0.5) + texture(noiseMap, fragpos.zy / 2.9).g * side.x * 0.5;
    float cracks = texture(noiseMap, fragpos.xy / 9.0).r * side.y + texture(noiseMap, fragpos.zy / 9.0).r * side.x;

    float breakup = (medium.r - 0.5) * 0.7 + (fine.r - 0.5) * 0.35;

    // --- materials
    float strata = 0.5 + 0.5 * sin(fragpos.y * 0.55 + large.r * 9.0 + cliff.r * 3.0);
    vec3 rock = mix(vec3(0.085, 0.078, 0.074), vec3(0.260, 0.226, 0.194), saturate(cliff.r * 0.7 + cracks * 0.6 - 0.15));
    rock *= mix(0.80, 1.12, strata);

    vec3 grass = mix(vec3(0.062, 0.105, 0.026), vec3(0.165, 0.185, 0.055), saturate(medium.g * 0.8 + fine.r * 0.4 - 0.1));
    grass = mix(grass, vec3(0.255, 0.215, 0.085), smoothstep(0.50, 0.85, large.g + breakup * 0.3)); // dry patches
    vec3 forest = vec3(0.026, 0.052, 0.020) * (0.55 + fine.g);
    grass = mix(grass, forest, smoothstep(0.44, 0.54, large.r + breakup * 0.40) * smoothstep(52.0, 28.0, altitude));

    vec3 sand = mix(vec3(0.40, 0.325, 0.205), vec3(0.54, 0.455, 0.305), fine.r);
    sand *= mix(0.50, 1.0, smoothstep(0.1, 1.3, altitude + breakup)); // wet

    rock  *= 0.55 + 0.9 * grain;
    grass *= 0.70 + 0.6 * grain;

    vec3 snow = vec3(0.80, 0.85, 0.92);

    // --- where they are
    float steep   = smoothstep(0.70, 0.52, N.y + breakup * 0.30 - altitude * 0.0012);
    float beach   = smoothstep(2.3, 0.9, altitude + breakup * 2.6);
    float snowy   = smoothstep(50.0, 66.0, altitude + breakup * 26.0) * smoothstep(0.50, 0.70, N.y + breakup * 0.12);
    float alpine  = smoothstep(36.0, 64.0, altitude + breakup * 24.0); // grass gives way to scree

    vec3 ground = mix(grass, rock * 0.92, alpine * 0.85);
    ground = mix(ground, sand, beach);
    vec3 albedo = mix(ground, rock, steep);
    albedo = mix(albedo, snow, snowy);

    // --- villages
    vec3 traces = villageTraces(p, max(length(dFdx(p)), length(dFdy(p))));
    vec3 gravel = mix(vec3(0.20, 0.165, 0.125), vec3(0.31, 0.27, 0.22), fine.g) * (0.7 + 0.6 * grain);
    albedo = mix(albedo, gravel, max(traces.b, traces.g * 0.45) * 0.85 * smoothstep(-0.2, 0.4, altitude));
    light *= vec2(villageShadow(fragpos + N * 0.12), 1.0 - 0.60 * traces.g * traces.g);

    albedo *= 1.0 - 0.30 * wet * (1.0 - snowy);

    // --- small bumps
    float bump = mix(0.35, 0.10, max(snowy, beach));
    vec2 flatSlope = (fine.ba - 0.5) + (medium.ba - 0.5) * 0.8;
    vec2 cliffSlope = cliff.ba - 0.5;
    vec3 detail = vec3(flatSlope.x, 0.0, flatSlope.y) * (1.0 - steep)
                + vec3(cliffSlope.x * side.y, cliffSlope.y, cliffSlope.x * side.x) * steep * 2.2;
    vec3 n = normalize(N - detail * bump * 2.0);

    // --- light
    float sun = max(dot(n, sunDirection), 0.0) * light.r;
    vec3 ambient = skyAmbient * (0.55 + 0.45 * n.y) * light.g;
    vec3 bounce = dimAtNight(vec3(0.16, 0.13, 0.09)) * max(0.0, 0.6 - 0.6 * dot(n, sunDirection) * lightStrength) * light.g;
    vec3 col = albedo * (sunColor * sun + ambient + bounce + beamLight(fragpos, n)
                         + LAMP_COLOR * traces.r * lampsOn() * 0.55);

    if (haze){
        col = reflectedFog(col, fragpos, camPos);
        vec3 toFrag = fragpos - camPos;
        float dist = length(toFrag);
        col = mix(col, hazeColor(toFrag / dist), hazeAmount(dist, 900.0));
    }
    fragcol = vec4(col, 1.0);
}
