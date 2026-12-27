#version 430 core

#include "common.glsl"
#include "village.glsl"
#include "foliage.glsl"

in vec3 world;
in vec3 normal;
in float light;
in vec3 look;
flat in vec2 colorSeed;
flat in float sunlit;
flat in float change_;
in float low;
flat in vec3 across;

uniform sampler2D noiseMap;
uniform sampler2D pictureNormal; // both are multiplied with the alpha of this one
uniform sampler2D pictureLook;   // light, brightness, color, trunk
uniform vec3 camPos;
uniform int kind; // TreeModels::Kind
uniform bool picture;
uniform bool haze; // only for the reflection

out vec4 fragcol;

void main(){
    vec3 toFrag = world - camPos;
    float dist = length(toFrag);
    vec3 V = -toFrag / dist, N;
    float open, bright, color;
    bool trunk;

    if (picture){
        // a little sharper than usual, otherwise the leaves melt into one smooth ball
        vec4 n = texture(pictureNormal, look.xy, -0.9);
        if (n.a < 0.40) discard;
        vec4 l = texture(pictureLook, look.xy, -0.9) / n.a;
        N = n.xyz / n.a * 2.0 - 1.0;
        N.xz = vec2(across.x * N.x - across.y * N.z, across.y * N.x + across.x * N.z);
        open = saturate(0.6 + (l.x - 0.6) * 1.25); bright = max(0.55 + (l.y - 0.55) * 1.5, 0.0); color = l.z;
        trunk = l.w > 0.5;
    }
    else {
        vec3 flat_ = cross(dFdx(world), dFdy(world));
        Foliage f = foliageAt(look, kind, abs(dot(normalize(flat_ + 1e-12), V)));
        if (!f.there) discard;
        N = normal;
        open = light; bright = f.bright; color = f.color;
        trunk = look.z < 0.5;
    }
    N = normalize(N);
    // the model dissolves while the picture appears
    float dither = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
    if (picture ? dither > change_ : dither < change_) discard;

    vec3 albedo;
    if (kind == 0) albedo = mix(vec3(0.021, 0.046, 0.022), vec3(0.044, 0.074, 0.025), colorSeed.x);
    else if (kind == 2) albedo = mix(vec3(0.105, 0.078, 0.068), vec3(0.135, 0.092, 0.070), colorSeed.x);
    else {
        albedo = mix(vec3(0.050, 0.096, 0.026), vec3(0.098, 0.136, 0.032), colorSeed.x);
        // the autumn comes to one after the other
        float turning = smoothstep(0.0, 0.12, colorSeed.y - 0.93 + 3.6 * winter);
        albedo = mix(albedo, mix(vec3(0.27, 0.16, 0.025), vec3(0.24, 0.085, 0.020), smoothstep(0.75, 1.0, colorSeed.x) * step(0.01, winter)), (0.65 + 0.25 * step(0.01, winter)) * turning);
    }
    if (trunk){
        float bark = texture(noiseMap, vec2((world.x + world.z) * 1.5, world.y * 9.0) / 3.6 + colorSeed).r;
        albedo = kind == 0 ? vec3(0.085, 0.055, 0.036) : mix(vec3(0.50, 0.48, 0.43), vec3(0.04), step(0.63, bark));
    }
    else albedo *= (0.25 + 1.35 * bright) * mix(vec3(0.88, 0.98, 1.05), vec3(1.16, 1.04, 0.80), color);

    float altitude = world.y - fogBottom;
    if (winter > 0.0){
        // on the upper side of the branches, and only a little on the thin ones of a birch
        float lies = trunk ? 0.35 * smoothstep(0.55, 0.75, N.y) : kind == 0 ? 0.88 * smoothstep(0.28, 0.80, N.y + (bright - 0.5) * 0.8) * smoothstep(0.30, 0.75, open) : 0.27 * smoothstep(-0.2, 0.7, N.y);
        albedo = mix(albedo, SNOW * (0.72 + 0.42 * bright), lies * snowCover(altitude + 14.0 * (colorSeed.y - 0.5)));
    }

    // the pictures are flat, but the shadows of the other trees fall on where the surface really is
    vec3 surface = world + N * (0.6 * across.z);
    // its own shadow is flat too and stands across the light, so its lower end is in front of the tree
    float forwards = 1.1 + 1.15 * max(low, 0.0) * sunDirection.y;
    float sun = sunlit * (dist < 420.0 ? treeShadow(surface + sunDirection * forwards + N * 0.25) : 1.0);
    float facing = dot(N, sunDirection);
    float direct = max(facing * 0.80 + 0.20, 0.0) * mix(0.35, 1.0, open);
    // the sun shines through the leaves
    float through = trunk || kind == 2 ? 0.0 : 0.45 * pow(max(dot(-V, sunDirection), 0.0), 3.0) * open;

    vec3 col = sunColor * sun * (direct + through) + skyAmbient * (0.68 + 0.42 * N.y) * mix(0.20, 1.0, open);
    col += fromGround(vec3(0.10, 0.11, 0.06), altitude) * (0.5 - 0.5 * N.y) * open;
    col += beamLight(world, N);
    col *= albedo;

    if (haze) col = mix(reflectedFog(col, world, camPos), hazeColor(-V), hazeAmount(dist, 900.0));
    fragcol = vec4(col, 1.0);
}
