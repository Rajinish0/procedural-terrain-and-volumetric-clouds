#version 430 core

#include "common.glsl"
#include "village.glsl"

in vec3 local;
in vec3 world;
in vec3 normal;
in vec2 uv;
flat in int layer;

uniform sampler2DArray horseColors;
uniform sampler2DArray horseNormals;
uniform vec3 camPos;
uniform float sunlit;     // 0 in the shadow of the mountains
uniform float waterHeight;
uniform bool haze;        // only for the reflection

out vec4 fragcol;

const int COAT = 0, HAIR = 1, CLOTHES = 2, EYE = 3, METAL = 4;
// of the people: skin and clothes, hair, and what is dyed in two colors
const int SKIN = 5, WIG = 6, TOP = 7, LOW = 8;
uniform vec3 topColor, lowColor;
uniform vec4 coat, mane, poncho; // other colors for other horses and riders, a: how much

// the direction of the strands, along the picture
vec3 alongStrands(){
    vec3 T = dFdy(world) * dFdx(uv.x) - dFdx(world) * dFdy(uv.x);
    return T / max(length(T), 1e-12);
}

// the normal map, without tangents in the mesh
vec3 bumped(vec3 N, vec3 n){
    vec3 px = dFdx(world), py = dFdy(world);
    vec2 ux = dFdx(uv), uy = dFdy(uv);
    vec3 a = cross(py, N), b = cross(N, px);
    vec3 T = a * ux.x + b * uy.x, B = -(a * ux.y + b * uy.y); // v points down in the pictures
    float len = max(dot(T, T), dot(B, B));
    if (len < 1e-20) return N;
    return normalize(mat3(T * inversesqrt(len), B * inversesqrt(len), N) * n);
}

void main(){
    vec3 V = normalize(camPos - world);
    vec3 N = normalize(normal), smoothN = N, T = vec3(0.0);
    vec3 albedo;
    float gloss = 0.003, sheen = 0.0, wrap = 0.10, strand = 0.0;
    if (layer == HAIR){
        // red: brightness, green: is there hair?, blue: how deep it lies
        vec3 s = pow(texture(horseColors, vec3(uv, 1.0), -0.7).rgb, vec3(1.0 / 2.2));
        vec2 texels = fwidth(uv) * vec2(textureSize(horseColors, 0).xy);
        if (s.g < mix(0.45, 0.30, saturate(log2(max(texels.x, 1.0)) * 0.3))) discard; // far away they would get too thin
        strand = s.r;
        albedo = mix(vec3(0.012, 0.007, 0.005), vec3(0.080, 0.042, 0.021), s.r) * (0.30 + 0.70 * s.b) * (0.8 + 0.6 * uv.y);
        if (mane.a > 0.0) albedo *= mane.rgb;
        T = alongStrands();
        wrap = 0.35;
        sheen = 0.5;
    }
    else if (layer >= SKIN){
        if (layer == WIG && texture(horseColors, vec3(uv, 1.0), -0.7).r < 0.18) discard;
        albedo = texture(horseColors, vec3(uv, 0.0), -0.6).rgb;
        if (layer == TOP) albedo *= topColor;
        else if (layer == LOW) albedo *= lowColor;
        // people who are outside all day. Shoes and caps are darker or not as red
        else if (layer == SKIN) albedo *= mix(vec3(1.0), vec3(0.74, 0.60, 0.52), smoothstep(0.12, 0.35, albedo.r) * smoothstep(1.05, 1.4, albedo.r / max(albedo.b, 0.01)));
        if (dot(N, V) < 0.0) N = -N;
        wrap = 0.16;
    }
    else {
        albedo = texture(horseColors, vec3(uv, float(min(layer, 2))), -0.6).rgb;
        albedo = mix(albedo, vec3(dot(albedo, vec3(0.3, 0.6, 0.1))), 0.14) * 0.93; // the sun makes the colors strong enough
        if (layer == COAT){
            vec3 n = texture(horseNormals, vec3(uv, 0.0), -0.5).xyz * 2.0 - 1.0;
            N = bumped(N, normalize(n));
            gloss = 0.006;
            // the white legs and the blaze stay
            if (coat.a > 0.0) albedo = mix(albedo, coat.rgb * clamp(dot(albedo, vec3(0.3, 0.6, 0.1)) / 0.11, 0.25, 1.9), coat.a * smoothstep(0.42, 0.24, albedo.b));
            sheen = 0.20;
            wrap = 0.22;
        }
        else if (layer == CLOTHES){
            if (dot(N, V) < 0.0) N = -N; // the poncho is thin
            if (poncho.a > 1.5){ // the gaucho on foot: his poncho is a square in the picture
                vec2 q = abs(mat2(0.561, 0.827, -0.827, 0.561) * (uv - vec2(0.7505, 0.1832)));
                if (max(q.x, q.y) < 0.134) albedo = poncho.rgb * clamp(dot(albedo, vec3(0.3, 0.6, 0.1)) / 0.09, 0.2, 3.0);
            }
            // the cloth from the shoulders to the knees, without the hands
            else if (poncho.a > 0.0 && local.y > 1.45 && local.y < 2.21 && min(distance(local, vec3(-0.145, 1.96, -0.50)), distance(local, vec3(0.140, 1.96, -0.50))) > 0.13)
                albedo = mix(albedo, poncho.rgb * clamp(dot(albedo, vec3(0.3, 0.6, 0.1)) / 0.09, 0.2, 3.0), poncho.a);
        }
        else if (layer == EYE){ albedo = vec3(0.010, 0.006, 0.004); gloss = 0.04; }
        else if (layer == METAL) gloss = 0.8;
    }

    // wet from the rain, and up to the legs from the water
    float soaked = max(wet, smoothstep(0.30, 0.0, world.y - waterHeight));
    albedo *= 1.0 - 0.40 * soaked;
    gloss += 0.07 * soaked;

    // it is darker below the belly and between the legs
    float open = 0.62 + 0.38 * smoothstep(0.55, 1.45, local.y + 0.25 * smoothN.y + 0.5 * abs(local.x));
    float facing = dot(N, sunDirection);
    float sun = saturate((facing + wrap) / (1.0 + wrap));
    if (sun > 0.0) sun *= sunlit * villageShadow(world + smoothN * 0.1);
    vec3 light = sunColor * sun + skyAmbient * (1.05 + 0.40 * N.y) * open;
    float altitude = world.y - waterHeight;
    vec3 around = winter > 0.0 ? mix(vec3(0.10, 0.11, 0.05), vec3(0.20, 0.21, 0.23), snowCover(altitude)) : vec3(0.10, 0.11, 0.05);
    light += sunColor * around * sunlit * (0.6 - 0.4 * N.y); // the lit meadow around it
    light += fromGround(vec3(0.10, 0.11, 0.06), altitude) * (0.5 - 0.5 * N.y); // from the grass
    light += beamLight(world, N);
    light = light * (1.0 - underground) + (underground > 0.0 ? underground * open * tunnelLight(world, N) : vec3(0.0));
    vec3 col = albedo * light;

    // fur shines softly, and glows at the edges when the light comes from behind
    vec3 H = normalize(sunDirection + V);
    if (layer == HAIR){
        // every hair is a thin cylinder, so the light makes bands across them
        float along = dot(T, H), across = sqrt(max(1.0 - along * along, 0.0)), shifted = saturate(across - 0.10 * strand);
        col += sunColor * sun * (vec3(0.007, 0.0055, 0.0045) * pow(across, 120.0) + vec3(0.014, 0.008, 0.0045) * pow(shifted, 30.0)) * (0.3 + strand);
    }
    float edge = pow(1.0 - saturate(dot(N, V)), 4.0);
    col += gloss * sunColor * sun * pow(max(dot(N, H), 0.0), layer == METAL ? 60.0 : mix(9.0, 60.0, soaked));
    col += (1.0 - underground) * sheen * (1.0 - 0.7 * soaked) * albedo * edge * (skyAmbient + sunColor * sunlit * pow(saturate(dot(-V, sunDirection)), 2.0) * 1.6);
    vec3 R = reflect(-V, N);
    col += soaked * (0.015 + 0.10 * edge) * skyColor(vec3(R.x, abs(R.y), R.z)) * 0.6;
    if (layer == EYE || layer == METAL){
        float fresnel = layer == EYE ? 0.05 + 0.6 * edge : 0.45;
        col += fresnel * skyColor(normalize(vec3(R.x, abs(R.y), R.z))) * (R.y > 0.0 ? 1.0 : 0.25);
        if (layer == EYE) col += sunColor * sun * 2.5 * pow(max(dot(N, H), 0.0), 500.0);
    }
    if (layer == CLOTHES || layer >= SKIN) col += wetShine(N, V) * 0.15;

    if (haze) col = applyHaze(reflectedFog(col, world, camPos), camPos, world, 900.0);
    fragcol = vec4(col, 1.0);
}
