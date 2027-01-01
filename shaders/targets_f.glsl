#version 430 core

// Bottles, cans, the board where they stand, and the revolver, see Targets

#include "common.glsl"
#include "village.glsl"

in vec3 local;
in vec3 world;
in vec3 normal;
in vec3 color;
flat in int material;

uniform vec3 camPos;
uniform float waterHeight;
uniform float sunlit; // 0 in the shadow of the mountains
uniform bool haze;    // only for the reflection
uniform vec3 tint;    // of the glass, or of the label
uniform sampler2D noiseMap;

out vec4 fragcol;

const int STEEL = 0, GRIP = 1, GLASS = 2, TIN = 3, WOOD = 4, LIGHT = 5, PAINTED = 6, HEMP = 7;

float line(float a, float b, float x, float soft){ return smoothstep(a - soft, a + soft, x) * smoothstep(b + soft, b - soft, x); }

void main(){
    vec3 toFrag = world - camPos;
    float dist = length(toFrag), altitude = world.y - waterHeight;
    vec3 V = -toFrag / dist, N = normalize(normal);
    if (dot(N, V) < 0.0) N = -N;

    vec3 albedo = color;
    float gloss = 0.0, sharp = 60.0, metal = 0.0, alpha = 1.0;
    if (material == STEEL){
        albedo *= 0.42 + 0.20 * texture(noiseMap, local.zy * 1.7).r;
        gloss = 0.4; metal = 0.5; sharp = 45.0;
    }
    else if (material == GRIP){
        albedo *= 0.70 + 0.60 * texture(noiseMap, local.yz * vec2(3.0, 0.7)).r;
        gloss = 0.35; sharp = 35.0;
    }
    else if (material == GLASS){ albedo = tint * color; gloss = 1.0; sharp = 180.0; }
    else if (material == TIN){
        if (color.r < 0.01){ // the label: a light band with a dark line above and below it
            float y = abs(local.y);
            albedo = mix(vec3(0.60, 0.55, 0.44), tint, smoothstep(0.020, 0.022, y));
            albedo = mix(albedo, tint * 0.35, smoothstep(0.018, 0.0195, y) * smoothstep(0.0235, 0.022, y));
            float turn = atan(local.x, local.z);
            albedo = mix(albedo, tint * 0.6, (1.0 - smoothstep(0.010, 0.0115, length(vec2(sin(turn * 1.5) * 0.026, local.y)))) * step(y, 0.018));
            albedo *= 0.80 + 0.35 * texture(noiseMap, vec2(turn * 0.16, local.y * 3.0)).r;
            gloss = 0.15; sharp = 20.0;
        }
        else { gloss = 0.6; metal = 0.75; sharp = 50.0; }
    }
    else if (material == LIGHT){ albedo *= 0.75; gloss = 0.9; sharp = 120.0; }
    else if (material == HEMP) albedo *= 0.75 + 0.5 * texture(noiseMap, vec2(local.y * 6.0, local.x * 9.0)).r;
    else if (material == PAINTED){
        // six boards, and old paint on the front: a red middle and two red rings
        float board = floor(local.x / 0.10 + 50.0), grain = texture(noiseMap, vec2(local.x * 5.2, local.y * 0.45) + board * 0.37).r, gap = abs(fract(local.x / 0.10) - 0.5);
        vec3 wood = vec3(0.235, 0.18, 0.125) * (0.55 + 0.85 * grain) * (0.85 + 0.3 * fract(board * 0.618));
        albedo = wood;
        if (color.r > 0.5){
            float r = length(local.xy), soft = max(0.0015, fwidth(r));
            float red = max(smoothstep(0.058 + soft, 0.058 - soft, r), max(line(0.115, 0.175, r, soft), line(0.235, 0.288, r, soft)));
            float worn = texture(noiseMap, local.xy * 1.9 + world.xz * 0.02).g * 0.6 + grain * 0.5;
            vec3 paint = mix(vec3(0.60, 0.56, 0.47), vec3(0.42, 0.050, 0.030), red) * (0.82 + 0.3 * grain);
            albedo = mix(paint, wood, smoothstep(0.64, 0.80, worn) * 0.85);
        }
        albedo *= 1.0 - 0.65 * smoothstep(0.455, 0.49, gap);
        albedo *= 1.0 - 0.35 * wet;
    }
    else { // WOOD, the sun has made it grey
        vec2 q = abs(normalize(normal).y) > 0.6 ? local.xz : vec2(local.x, local.y);
        float grain = texture(noiseMap, q * vec2(0.45, 5.2)).r, stains = texture(noiseMap, world.xz / 5.0 + world.y / 4.0).g;
        albedo *= (0.55 + 0.85 * grain) * (0.78 + 0.44 * stains);
        albedo = mix(albedo, vec3(dot(albedo, vec3(0.35, 0.45, 0.20))) * vec3(1.08, 1.02, 0.94), 0.45);
        if (local.y < -0.80) albedo *= 0.75; // the damp from the ground
        albedo *= 1.0 - 0.40 * wet;
    }

    // --- snow
    if (winter > 0.0 && material == WOOD){
        float lies = smoothstep(0.6, 0.9, N.y) * snowCover(altitude) * 0.9;
        albedo = mix(albedo, SNOW, lies);
    }

    // --- light
    float sun = max(dot(N, sunDirection), 0.0) * sunlit * (1.0 - underground), open = 1.0;
    if (sunlit > 0.0) open = haze ? 1.0 : villageShadow(world + N * 0.05 + sunDirection * 0.06);
    sun *= open;
    vec3 ambient = skyAmbient * (0.62 + 0.38 * N.y) * (1.0 - underground);
    vec3 light = sunColor * sun + ambient + (1.0 - underground) * fromGround(vec3(0.15, 0.13, 0.09), altitude) * max(0.0, 0.5 - 0.5 * N.y) * lightStrength;
    light += beamLight(world, N) + underground * tunnelLight(world, N);

    vec3 R = reflect(-V, N);
    float facing = max(dot(N, V), 0.0), fresnel = 0.04 + 0.96 * pow(1.0 - facing, 5.0);
    vec3 mirrored = skyColor(vec3(R.x, abs(R.y), R.z)) * mix(0.30, 1.0, smoothstep(-0.25, 0.25, R.y)) * (1.0 - 0.9 * underground);
    float spark = pow(max(dot(R, sunDirection), 0.0), sharp) * sunlit * open;

    vec3 col;
    if (material == GLASS){
        // what comes through it: thicker at its sides, and bright when the sun is behind it
        float thick = 1.0 - facing;
        vec3 through = (skyAmbient * 0.95 + sunColor * sunlit * open * (0.10 + 0.45 * pow(max(dot(-V, sunDirection), 0.0), 3.0) + 0.16 * max(dot(-N, sunDirection), 0.0))) * (1.0 - underground);
        col = pow(albedo, vec3(1.0 + 0.7 * thick)) * (through + 0.25 * light) * 1.35;
        alpha = mix(0.58, 0.95, max(thick * thick, fresnel));
        col += fresnel * mirrored * 1.1 + 0.05 * mirrored + sunColor * spark * 1.6;
        alpha = max(alpha, min(spark, 1.0));
    }
    else {
        col = albedo * light * (1.0 - 0.75 * metal);
        col += gloss * fresnel * 0.8 * mirrored + metal * albedo * mirrored * 1.15;
        col += gloss * sunColor * spark * 0.8;
        if (material == WOOD) col += wetShine(N, V) * 0.6 * (1.0 - underground);
    }

    if (material == LIGHT){ // the glass with the flame in it
        col = mix(col, col * 0.8 + LAMP_COLOR * (0.35 + 2.6 * pow(facing, 1.5)), lampsOn());
        col += LAMP_COLOR * 2.4 * lampsOn() * smoothstep(0.05, 0.0, length(local.xz)) * facing;
    }

    if (haze) col = applyHaze(reflectedFog(col, world, camPos), camPos, world, 900.0);
    fragcol = vec4(col, alpha);
}
