#version 430 core

// The railway and the trains, see RailwayModels for the materials

#include "common.glsl"
#include "village.glsl"
#include "ground.glsl"

in vec3 local;
in vec3 world;
in vec3 normal;
in vec3 color;
in float sunlit;
flat in int material;

uniform vec3 camPos;
uniform float waterHeight;
uniform bool haze; // only for the reflection
uniform bool isTrain;
uniform vec2 lampSides; // are the lamps of a car switched on, in front and behind

out vec4 fragcol;

const int PAINT = 0, GLASS = 1, LAMP = 2, WOOD = 3, METAL = 4, BALLAST = 5, STONES = 6, BLACK = 7, BODY = 8, ROOF = 9, TURF = 10, TUBE = 11, GLOW = 12, INNER_RAIL = 13, HOT = 14;

// In a tunnel there is a lamp every 9 m. d: along the track, p: across and above the rails, n: the normal there
vec3 lampsAt(float d, vec2 p, vec2 n){
    vec3 sum = vec3(0.05);
    for (int i = -1; i <= 1; ++i){
        vec3 way = vec3((floor(d / 9.0) + 0.5 + float(i)) * 9.0 - d, vec2(0.0, 4.9) - p);
        float r = length(way);
        sum += (0.25 + 0.75 * max(dot(way.yz / r, n), 0.0)) / (1.0 + 0.06 * r * r);
    }
    return TUNNEL_COLOR * lampPower() * sum;
}

float hash(vec2 p){
    vec3 q = fract(p.xyx * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

void main(){
    if (material == BLACK){ fragcol = vec4(0.0, 0.0, 0.0, 1.0); return; }
    vec3 toFrag = world - camPos;
    float dist = length(toFrag), altitude = world.y - waterHeight;
    vec3 V = -toFrag / dist, N = normalize(normal);
    if (dot(N, V) < 0.0) N = -N;
    vec3 flatN = N;

    vec3 albedo = color, emission = vec3(0.0);
    float gloss = 0.0, open = 1.0, rough = 0.0;
    bool inTunnel = false;
    vec3 under = vec3(0.0); // light of the lamps in a tunnel
    vec4 stains = texture(noiseMap, world.xz / 9.0 + world.y / 7.0);
    // the direction along a surface with its own coordinates, for the relief
    vec3 along = normalize(cross(vec3(0.0, 1.0, 0.0), abs(N.y) > 0.9 ? vec3(1.0, 0.0, 0.0) : N)), up = cross(N, along);

    if (material == BALLAST){ // color: across, along
        vec4 stones = texture(ground, vec3(world.xz / 1.9, PEBBLES)), other = texture(ground, vec3(world.zx / 0.83 + 0.4, PEBBLES));
        float near = smoothstep(70.0, 15.0, dist);
        albedo = mix(vec3(0.150, 0.138, 0.125), vec3(0.105, 0.080, 0.062), smoothstep(1.15, 0.5, abs(abs(color.x) - 0.2) + stains.r * 0.6)); // rust and oil
        albedo *= mix(1.0, 0.35 + 1.3 * mix(stones.r, other.r, 0.5), near);
        N = normalize(N - near * vec3(stones.b + other.g - 1.0, 0.0, stones.a - 0.5) * 1.1);
        // sleepers of wood
        float k = color.y / 0.62, pixel = fwidth(k), inside = abs(fract(k) - 0.5) * 0.62;
        float sleeper = smoothstep(0.135 + pixel * 0.31, 0.115 - pixel * 0.31, inside) * smoothstep(1.32, 1.28, abs(color.x));
        sleeper = mix(0.42 * step(abs(color.x), 1.3), sleeper, smoothstep(0.9, 0.35, pixel));
        float age = hash(vec2(floor(k), 3.0));
        vec3 wood = mix(vec3(0.075, 0.056, 0.042), vec3(0.150, 0.130, 0.110), age) * (0.75 + 0.5 * texture(noiseMap, vec2(color.x * 0.05, floor(k) * 0.37 + color.y * 1.3)).r);
        albedo = mix(albedo, wood, sleeper * (1.0 - 0.35 * stones.g * near));
        N = normalize(mix(N, flatN, sleeper));
        // darker next to the rails
        open = 1.0 - 0.45 * smoothstep(0.16, 0.05, abs(abs(color.x) - 0.75));
        open *= 1.0 - color.z;
        inTunnel = color.z > 0.0;
        if (inTunnel) under = color.z * (1.0 - 0.45 * smoothstep(0.16, 0.05, abs(abs(color.x) - 0.75))) * lampsAt(color.y, vec2(color.x, -0.15), vec2(0.0, 1.0));
        rough = stones.g;
    }
    else if (material == STONES){ // blocks in rows. color: along, height
        const float ROW = 0.42;
        float row = floor(color.y / ROW), shift = hash(vec2(row, 1.7));
        float wide = mix(0.62, 0.98, hash(vec2(row, 5.1))), k = color.x / wide + shift * 7.0;
        vec2 block = vec2(floor(k), row), q = vec2(fract(k) * wide, fract(color.y / ROW) * ROW);
        vec2 edge = min(q, vec2(wide, ROW) - q);
        float blur = max(fwidth(color.x), fwidth(color.y)), fade = smoothstep(0.30, 0.08, blur);
        float gap = smoothstep(0.032 + blur, 0.010, min(edge.x, edge.y) + (stains.b - 0.5) * 0.03) * fade;
        vec3 w = flatN * flatN;
        vec4 chips = w.y > 0.5 ? texture(ground, vec3(world.xz / 2.2, ROCK)) : texture(ground, vec3((w.x > w.z ? world.zy : world.xy) / 2.2 + 0.37 * block, ROCK));
        float shade = hash(block);
        albedo = mix(vec3(0.150, 0.146, 0.140), vec3(0.275, 0.258, 0.232), mix(0.5, shade, fade)) * mix(0.75, 1.18, stains.r);
        albedo *= 1.0 + 1.5 * (chips.r - 0.5);
        albedo = mix(albedo, albedo * vec3(0.55, 0.53, 0.50), gap);
        // every block is a little round and not quite even
        vec2 slope = vec2(smoothstep(0.10, 0.0, q.x) - smoothstep(0.10, 0.0, wide - q.x), smoothstep(0.10, 0.0, q.y) - smoothstep(0.10, 0.0, ROW - q.y)) * 0.55
                   + (vec2(hash(block + 3.1), hash(block + 8.7)) - 0.5) * 0.22 + (chips.ba - 0.5) * 0.9;
        N = normalize(N - (along * slope.x + up * slope.y) * fade);
        // water runs down, moss grows on top and near the ground
        float streak = texture(noiseMap, vec2(color.x / 11.0, color.y / 90.0)).g;
        albedo *= 1.0 - 0.35 * smoothstep(0.5, 0.75, streak);
        float moss = smoothstep(0.55, 0.85, flatN.y + stains.g * 0.5) * 0.7 + 0.35 * smoothstep(0.58, 0.72, stains.g);
        albedo = mix(albedo, vec3(0.062, 0.078, 0.032), moss * 0.6);
        albedo = mix(albedo, vec3(0.030, 0.036, 0.022), 0.75 * smoothstep(0.9, 0.2, altitude + (stains.r - 0.5) * 0.5)); // seaweed
        open = 1.0 - color.z;
    }
    else if (material == TUBE){ // color: along, around from the highest point, how dark it would be without lamps
        float a = abs(color.y) / 2.4;
        vec2 q = a < 1.5708 ? vec2(2.4 * sin(a), 2.9 + 2.4 * cos(a)) : vec2(2.4, 2.9 - (abs(color.y) - 3.77)), inwards = a < 1.5708 ? -vec2(sin(a), cos(a)) : vec2(-1.0, 0.0);
        // stones up to the shoulder, plaster above, stained with soot
        const float ROW = 0.42;
        float row = floor(color.y / ROW), wide = mix(0.62, 0.98, hash(vec2(row, 5.1))), k = color.x / wide + hash(vec2(row, 1.7)) * 7.0;
        vec2 inBlock = vec2(fract(k) * wide, fract(color.y / ROW) * ROW), edge = min(inBlock, vec2(wide, ROW) - inBlock);
        float blur = max(fwidth(color.x), fwidth(color.y)), fade = smoothstep(0.30, 0.08, blur);
        vec4 dirt = texture(noiseMap, vec2(color.x / 13.0, color.y / 7.0)), chips = texture(ground, vec3(color.xy / 2.2, ROCK));
        albedo = mix(vec3(0.150, 0.146, 0.140), vec3(0.275, 0.258, 0.232), mix(0.5, hash(vec2(floor(k), row)), fade)) * mix(0.7, 1.2, dirt.r) * (1.0 + 1.5 * (chips.r - 0.5));
        albedo *= 1.0 - 0.45 * smoothstep(0.032 + blur, 0.010, min(edge.x, edge.y)) * fade;
        albedo *= mix(1.0, 0.55, smoothstep(2.2, 0.4, abs(color.y) + dirt.g)); // soot above the train
        albedo *= 1.0 - 0.35 * smoothstep(0.55, 0.75, texture(noiseMap, vec2(color.x / 5.0, color.y / 60.0)).g); // water
        open = 1.0 - color.z;
        inTunnel = true;
        under = lampsAt(color.x, q, inwards) * color.z;
    }
    else if (material == INNER_RAIL){ // color: along, across, dark
        albedo = abs(flatN.y) > 0.7 ? vec3(0.42) : vec3(0.06, 0.04, 0.03);
        open = 1.0 - color.z;
        inTunnel = true;
        under = color.z * lampsAt(color.x, vec2(color.y, 0.0), vec2(0.0, 1.0));
    }
    else if (material == GLOW){
        albedo = vec3(0.3);
        emission = color * mix(7.0, 3.5, night);
    }
    else if (material == WOOD){
        float plank = (abs(flatN.y) > 0.5 ? dot(local.xz, vec2(1.0, 0.31)) : local.y) / 0.17, pixel = fwidth(plank);
        albedo *= mix(1.0, (0.78 + 0.44 * hash(vec2(floor(plank), 2.0))) * (1.0 - 0.45 * smoothstep(0.42, 0.49, abs(fract(plank) - 0.5))), smoothstep(0.7, 0.2, pixel));
        albedo *= 0.8 + 0.4 * stains.r;
    }
    else if (material == METAL) gloss = 0.5;
    else if (material == HOT) gloss = 0.55;
    else if (material == PAINT){
        gloss = isTrain ? 0.4 : 0.15;
        // rust on the bridges
        if (!isTrain) albedo = mix(albedo, vec3(0.150, 0.062, 0.030), 0.55 * smoothstep(0.60, 0.78, stains.r + 0.25 * stains.b));
    }
    else if (material == BODY){ // the coaches are made of painted boards, with thin golden lines
        float y = local.y, blur = fwidth(y) + 0.004;
        float board = (abs(flatN.y) > 0.5 || abs(color.x) > 1.0 ? local.x : local.z + local.x) / 0.115, pixel = fwidth(board);
        float grain = texture(noiseMap, vec2(floor(board) * 0.137 + board * 0.02, y / 7.0)).r;
        albedo = vec3(0.215, 0.040, 0.020) * mix(1.0, 0.80 + 0.40 * hash(vec2(floor(board), 4.0)), smoothstep(0.8, 0.3, pixel)) * (0.82 + 0.36 * grain);
        albedo *= 1.0 - 0.55 * smoothstep(0.40, 0.47, abs(fract(board) - 0.5)) * smoothstep(0.6, 0.2, pixel);
        for (int i = 0; i < 3; ++i) albedo = mix(albedo, vec3(0.62, 0.44, 0.17), smoothstep(blur, -blur, abs(y - vec3(1.88, 1.28, 2.96)[i]) - 0.016));
        albedo = mix(albedo, vec3(0.040), smoothstep(1.16 + blur, 1.16 - blur, y));
        albedo = mix(albedo, vec3(0.115, 0.085, 0.060), 0.5 * smoothstep(1.75, 0.95, y) * (0.4 + 0.6 * texture(noiseMap, vec2(local.z / 13.0, y / 9.0)).r)); // dust
        gloss = 0.45;
    }
    else if (material == GLASS){
        albedo = vec3(0.014, 0.018, 0.024);
        emission = color * 0.60 * lampsOn();
        gloss = 1.0;
    }
    else if (material == LAMP){
        float on = lampsOn();
        if (isTrain) on = (local.z < 0.0 ? lampSides.x : lampSides.y) * max(on, 0.35);
        albedo = color * 0.4 + 0.1;
        emission = color * (isTrain ? 5.0 : 3.0) * on;
    }
    else if (material == ROOF){
        albedo *= 0.8 + 0.4 * hash(floor(vec2(local.x + local.z, local.y) * 3.0));
        gloss = 0.1;
    }
    else if (material == TURF){ // the same grass as around it, see terrain.glsl
        vec2 p = world.xz;
        Cover c = coverAt(texture(noiseMap, p / 310.0), texture(noiseMap, p.yx / 71.0), texture(noiseMap, p / 13.0), altitude, N.y);
        vec4 blades = texture(ground, vec3(p / 2.7, GRASS)), tufts = texture(ground, vec3(mat2(0.8, 0.6, -0.6, 0.8) * p / 15.0, GRASS));
        albedo = c.grass * (0.25 + 1.5 * blades.r) * (0.45 + 1.1 * tufts.r);
        vec2 slope = (blades.ba - 0.5) * 0.45 + (tufts.ba - 0.5) * 0.55;
        N = normalize(N - vec3(slope.x, 0.0, slope.y));
    }
    if (material != GLASS && material != LAMP) albedo *= 1.0 - 0.38 * wet * (material == BODY ? 0.3 : 1.0);

    // --- snow. The trains keep the rails free
    if (winter > 0.0 && material != GLASS && material != LAMP && material != GLOW && material != TUBE && material != INNER_RAIL && material != HOT && !(material == METAL && !isTrain)){
        float lies = smoothstep(0.55, 0.85, flatN.y + (stains.r - 0.5) * 0.5) * snowCover(altitude) * open;
        if (material == BALLAST) lies *= mix(0.55, 1.0, smoothstep(0.35, 0.6, stains.g + 0.25 * smoothstep(0.9, 1.5, abs(color.x)) - 0.3 * rough)) * smoothstep(0.06, 0.16, abs(abs(color.x) - 0.75));
        if (material == STONES) lies = max(lies, 0.35 * smoothstep(0.62, 0.75, stains.r) * snowCover(altitude) * open);
        if (material == BODY || material == PAINT) lies *= isTrain ? 0.75 : 1.0;
        albedo = mix(albedo, SNOW, lies);
        gloss *= 1.0 - lies;
        N = normalize(mix(N, flatN, 0.6 * lies));
    }

    // --- light
    float sun = max(dot(N, sunDirection), 0.0) * step(0.0, dot(flatN, sunDirection) + 0.02) * sunlit * open;
    if (sun > 0.0 && !haze) sun *= villageShadow(world + flatN * 0.16 + sunDirection * 0.12);
    if (isTrain && local.y < 1.0) open *= mix(0.35, 1.0, saturate(local.y)); // below the cars
    vec3 light = sunColor * sun + skyAmbient * (0.60 + 0.40 * N.y) * open;
    if (inTunnel) light += under;
    light += fromGround(vec3(0.16, 0.13, 0.09), altitude) * max(0.0, 0.5 - 0.5 * N.y) * lightStrength * open;
    light += beamLight(world, N);
    if (isTrain && underground > 0.0) light = light * (1.0 - underground) + underground * tunnelLight(world, N);
    vec3 col = albedo * light + emission;

    float fresnel = 0.04 + 0.96 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 R = reflect(-V, N);
    col += gloss * fresnel * skyColor(vec3(R.x, abs(R.y), R.z)) * open;
    if (material == METAL && !isTrain && color.r > 0.3) col += 0.35 * skyColor(vec3(R.x, abs(R.y), R.z)) * open; // the wheels polish the rails
    if (material != GLASS && material != LAMP) col += wetShine(N, V) * open * 0.7;
    col += gloss * sunColor * sun * pow(max(dot(R, sunDirection), 0.0), 90.0) * 1.1;

    if (haze) col = mix(reflectedFog(col, world, camPos), hazeColor(-V), hazeAmount(dist, 900.0));
    fragcol = vec4(col, 1.0);
}
