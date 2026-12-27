#version 430 core

#include "common.glsl"
#include "village.glsl"

in vec3 local;
in vec3 world;
flat in vec3 size;
flat in vec4 color;     // and a random number
flat in vec4 roofColor; // and whether there are windows
flat in int meshMaterial;
flat in float sunlit;

uniform vec3 camPos;
uniform bool haze; // only for the reflection

out vec4 fragcol;

const int WALL = 0, ROOF = 1, STONE = 2, WHITE = 3, WOOD = 4, LAMP = 5, STRIPES = 6, PAINT = 7, GLASS = 8;
const vec3 TRIM = vec3(0.66, 0.65, 0.61);

float hash(vec3 p){
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.x + p.y) * p.z);
}

// 1 inside of a shape, with soft edges as wide as a pixel
float cover(float distance, float pixel){
    return saturate(0.5 - distance / pixel);
}

float rect(vec2 p, vec2 halfSize){
    vec2 d = abs(p) - halfSize;
    return max(d.x, d.y);
}

// thin lines disappear when they get smaller than a pixel
float lines(float x, float pixel){
    return smoothstep(0.12, 0.0, abs(fract(x) - 0.5)) * smoothstep(0.7, 0.2, pixel);
}

void main(){
    vec3 toFrag = world - camPos;
    float dist = length(toFrag);
    vec3 V = -toFrag / dist;

    // all faces are flat
    vec3 N = normalize(cross(dFdx(toFrag), dFdy(toFrag)));
    if (dot(N, V) < 0.0) N = -N;
    vec3 L = abs(cross(dFdx(local), dFdy(local)));

    float seed = color.a;
    vec3 albedo = color.rgb, emission = vec3(0.0);
    float glass = 0.0;
    float grime = hash(floor(world * 1.7)) * 0.10 + 0.93;

    int material = local.y < 0.0 && meshMaterial == WALL ? STONE : meshMaterial;
    if (material == WALL){
        bool gable = L.x > L.z;
        float u = gable ? local.z : local.x, width = gable ? size.z : size.x;
        float pixel = max(length(vec2(dFdx(u), dFdy(u))), length(vec2(dFdx(local.y), dFdy(local.y)))) + 1e-4;
        float side = (gable ? 2.0 : 0.0) + (dot(N, vec3(1.0, 0.0, 0.37)) > 0.0 ? 1.0 : 0.0);
        bool front = !gable && local.z > 0.0;

        albedo *= 1.0 - 0.22 * lines(local.y / 0.26, pixel / 0.26);
        albedo = mix(albedo, TRIM, cover(0.5 * width - abs(u) - 0.13, pixel)); // corners

        if (roofColor.a > 0.5){
            const float FLOOR = 2.35;
            float columns = max(floor(width / 1.65), 1.0), spacing = width / columns;
            vec2 cell = vec2(floor((u + width * 0.5) / spacing), floor(local.y / FLOOR));
            vec2 q = vec2((fract((u + width * 0.5) / spacing) - 0.5) * spacing, local.y - cell.y * FLOOR - 1.40);
            bool wall = (cell.y + 1.0) * FLOOR < size.y + 0.25;
            if (gable && local.y > size.y - 0.1){ // below the roof
                cell = vec2(0.0, 9.0);
                q = vec2(u, local.y - size.y - 0.45);
                wall = true;
            }
            vec2 halfSize = vec2(0.36, cell.y > 8.0 ? 0.36 : 0.50);
            bool door = front && cell.y == 0.0 && cell.x == floor(columns * 0.5);
            if (door){
                q.y = local.y - 1.0;
                halfSize = vec2(0.42, 1.0);
            }

            // very far away only the average is left
            float far = smoothstep(0.35, 1.1, pixel);
            float average = 4.0 * halfSize.x * halfSize.y / (spacing * FLOOR);
            float d = rect(q, halfSize);
            float frame  = wall ? mix(cover(d - 0.12, pixel), average * 1.5, far) : 0.0;
            float inside = wall ? mix(cover(d, pixel), average, far) : 0.0;
            albedo = mix(albedo, TRIM, frame);
            if (door && far < 0.5)
                albedo = mix(albedo, mix(vec3(0.10, 0.035, 0.02), vec3(0.03, 0.09, 0.10), step(0.5, seed)), inside);
            else {
                float bars = min(abs(q.x), abs(q.y - 0.12));
                inside *= 1.0 - cover(bars - 0.035, pixel) * (1.0 - far) * smoothstep(0.2, 0.05, pixel);
                albedo = mix(albedo, vec3(0.012, 0.016, 0.022), inside);
                glass = inside;

                // not everybody is at home, and nobody switches on the light at the same time
                float id = hash(vec3(cell * 7.0 + 3.0, side * 13.0 + seed * 531.0));
                float when = hash(vec3(cell * 3.0 + 1.0, side * 5.0 + seed * 977.0));
                float on = step(id, 0.62) * smoothstep(0.0, 0.06, night - 0.22 - 0.60 * when);
                on = mix(on, 0.62 * smoothstep(0.22, 0.82, night), far);
                vec3 warm = mix(vec3(1.0, 0.47, 0.13), vec3(1.0, 0.66, 0.30), when * when);
                emission = warm * inside * on * (0.65 + 0.75 * fract(id * 37.0)) * (0.80 + 0.35 * smoothstep(0.5, -0.5, q.y));
            }
        }
    }
    else if (material == ROOF){
        float pixel = length(vec2(dFdx(local.y), dFdy(local.y))) / 0.22;
        albedo = roofColor.rgb * (1.0 - 0.35 * lines(local.y / 0.22, pixel)) * (0.85 + 0.3 * hash(floor(vec3(local.x * 2.2, local.y / 0.22, seed * 91.0))));
    }
    else if (material == STONE) albedo = vec3(0.17, 0.16, 0.15) * (0.70 + 0.6 * hash(floor(local * vec3(1.6, 2.6, 1.6)) + seed * 57.0));
    else if (material == WHITE) albedo = TRIM;
    else if (material == WOOD)  albedo = vec3(0.15, 0.115, 0.085) * (0.8 + 0.4 * hash(floor(local * vec3(0.4, 1.0, 3.5)) + seed * 31.0));
    else if (material == STRIPES) albedo = fract(local.y / size.y * 2.0 + 0.02) < 0.5 ? color.rgb : roofColor.rgb;
    else if (material == GLASS){ albedo = vec3(0.012, 0.016, 0.022); glass = 1.0; }
    else if (material == LAMP){
        albedo = vec3(0.45, 0.42, 0.34);
        emission = LAMP_COLOR * 3.0 * lampsOn();
    }
    albedo *= grime;
    if (material == ROOF || material == WOOD || material == STONE) albedo *= 1.0 - 0.35 * wet;

    float altitude = world.y - fogBottom;
    if (winter > 0.0 && glass < 0.5 && material != LAMP){
        float lies = smoothstep(0.30, 0.55, N.y) * snowCover(altitude);
        // on the wood of the piers people have walked
        if (material == WOOD) lies *= 0.55 + 0.35 * hash(floor(local * vec3(0.9, 1.0, 2.1)) + seed * 31.0);
        albedo = mix(albedo, SNOW * (0.97 + 0.03 * grime), lies);
    }

    // --- light
    float sun = max(dot(N, sunDirection), 0.0);
    if (sun > 0.0) sun *= sunlit * villageShadow(world + N * 0.14);
    float ground = saturate(local.y / 2.5 + 0.35); // it gets darker between the houses
    vec3 light = sunColor * sun + skyAmbient * (0.62 + 0.38 * N.y) * mix(0.62, 1.0, ground);
    light += fromGround(vec3(0.15, 0.14, 0.10), altitude) * (0.5 - 0.5 * N.y);
    light += beamLight(world, N);
    light += LAMP_COLOR * lampsOn() * roofColor.a * 0.20 * exp(-max(local.y, 0.0) * 0.55); // from the ground
    vec3 col = albedo * light + emission;

    if (material == ROOF || material == WOOD) col += wetShine(N, V) * 0.7;
    if (glass > 0.0){
        float fresnel = 0.05 + 0.95 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
        vec3 R = reflect(-V, N);
        col += glass * fresnel * skyColor(vec3(R.x, abs(R.y), R.z));
        col += glass * sunColor * sun * pow(max(dot(R, sunDirection), 0.0), 200.0) * 4.0;
    }
    if (haze) col = mix(reflectedFog(col, world, camPos), hazeColor(-V), hazeAmount(dist, 900.0));
    fragcol = vec4(col, 1.0);
}
