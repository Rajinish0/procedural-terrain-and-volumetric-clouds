// The ground, for e_f.glsl and e_far_f.glsl. With FAR there are only the pictures that can still be
// seen from more than 250 m away, that is faster than looking at the distance for every pixel

#include "common.glsl"
#include "village.glsl"
#include "ground.glsl"
#include "circuit.glsl"

in vec2 heightCoord;
in vec2 lightCoord;
in vec3 fragpos;
flat in vec3 normalScale;

uniform sampler2D normalMap; // x and z * 0.5 + 0.5
// how high the mountains rise around this point: 11 directions from sunrise to sunset as angles
// (1 = straight up), and in the last channel how open the surroundings are
uniform sampler2DArray lightMap;
uniform vec4 horizonWeights[3];
uniform vec3 camPos;
uniform float waterHeight;
uniform bool haze; // only for the reflection, the main image gets its haze in composite.glsl

out vec4 fragcol;

#ifdef TUNNELS
uniform vec4 cuts[64]; // two points on the rails each, see Railway::cut
uniform int cutCount;

bool isInTunnel(vec3 p){
    for (int i = 0; i < cutCount; ++i){
        vec3 a = cuts[2*i].xyz, d = cuts[2*i + 1].xyz - a;
        vec2 q = p.xz - a.xz;
        float along = length(d.xz), t = dot(q, d.xz) / (along * along);
        if (t < -0.06 || t > 1.06) continue;
        float x = abs(q.x * d.z - q.y * d.x) / along, y = p.y - a.y - d.y * t;
        if (x < 2.5 && y > -1.9 && y < 2.9 + 2.5 * sqrt(max(1.0 - x * x / 6.25, 0.0))) return true;
    }
    return false;
}
#endif

const vec4 PLAIN = vec4(0.5); // what a picture looks like from far away

void main(){
#ifdef TUNNELS
    if (isInTunnel(fragpos)) discard;
#endif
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
    Cover c = coverAt(large, medium, fine, altitude, N.y);

    // cliffs are projected from the side, from above the texture would be stretched
    vec2 side = N.xz * N.xz;
    side *= side;
    side *= side;
    side = side.x + side.y > 1e-8 ? side / (side.x + side.y) : vec2(1.0, 0.0);
    vec4 cliff = texture(noiseMap, fragpos.zy / vec2(34.0, 21.0)) * side.x
               + texture(noiseMap, fragpos.xy / vec2(34.0, 21.0)) * side.y;

    // The pictures of the materials. Each one is only looked up where it is needed, so the
    // sharpness can't be left to the graphics card. It is between the one along and the one across
    // the view, the ground is seen from the side most of the time
    float along = length(dFdx(fragpos)), across = length(dFdy(fragpos)), widest = max(along, across);
    float pixel = haze ? 1e3 : widest, sharp = log2(512.0 * max(pow(widest, 0.6) * pow(min(along, across), 0.4), 1e-4));
    // until: size of a pixel where the details can't be seen any more
    #define PICTURE(layer, at, size, until) (pixel >= until ? PLAIN : mix(PLAIN, textureLod(ground, vec3((at) / (size), layer), sharp - log2(size)), smoothstep(until, until * 0.5, pixel)))
    #ifdef FAR
        #define CLOSE_PICTURE(layer, at, size, until) PLAIN
    #else
        #define CLOSE_PICTURE PICTURE
    #endif

    float steep = smoothstep(0.76, 0.50, N.y + c.breakup * 0.30 - altitude * 0.0012);
    float rocky = max(steep, c.alpine);

    // --- rock: big faces, and the same picture once more for the details
    vec4 faces = PLAIN, chips = PLAIN;
    if (rocky > 0.0 && pixel < 2.5){
        const vec2 SQUEEZE = vec2(1.0, 1.3);
        faces = vec4(0.0); chips = vec4(0.0);
        if (side.x > 0.06){
            faces += side.x * PICTURE(ROCK, fragpos.zy * SQUEEZE, 31.0, 2.5);
            chips += side.x * CLOSE_PICTURE(ROCK, fragpos.zy * SQUEEZE + 2.3, 6.3, 0.40);
        }
        if (side.y > 0.06){
            faces += side.y * PICTURE(ROCK, fragpos.xy * SQUEEZE, 31.0, 2.5);
            chips += side.y * CLOSE_PICTURE(ROCK, fragpos.xy * SQUEEZE + 2.3, 6.3, 0.40);
        }
        float used = side.x * step(0.06, side.x) + side.y * step(0.06, side.y);
        faces /= used;
        chips /= used;
    }
    // where a face looks up there is a ledge
    float ledge = (0.5 - faces.a) * 0.9 + (0.5 - chips.a) * 0.25;
    steep = smoothstep(0.76, 0.50, N.y + c.breakup * 0.30 - altitude * 0.0012 + ledge * step(0.001, steep) * 0.8);
    float snowy = smoothstep(0.0, 1.0, c.snow + ledge * 0.8 * c.snow);
    if (winter > 0.0) snowy = max(snowy, 0.75 * smoothstep(0.02, 0.30, ledge + 0.9 * (cliff.r - 0.52)) * snowCover(altitude) * smoothstep(0.12, 0.45, N.y) * smoothstep(0.3, 1.0, altitude));

    // --- grass, twice as well: the blades, and tufts that can still be seen from the boat
    vec4 blades = PLAIN, tufts = PLAIN;
    float grassy = (1.0 - steep) * (1.0 - snowy) * (1.0 - c.alpine * 0.6);
    if (grassy > 0.0 && c.beach < 1.0){
        blades = CLOSE_PICTURE(GRASS, p, 2.7, 0.22);
        const mat2 TURN = mat2(0.8, 0.6, -0.6, 0.8); // so that nobody sees how it repeats
        tufts = PICTURE(GRASS, TURN * p, 15.0, 0.90);
    }

    // the last blades look out of the first snow, and the wind makes ripples in it
    vec4 drifts = PLAIN;
    if (winter > 0.0 && snowy > 0.0){
        snowy = mix(snowy, smoothstep(0.25, 0.75, snowy + (0.5 - mix(tufts.g, blades.g, 0.3)) * 0.8 * (1.0 - snowy)), 1.0 - steep);
        drifts = PICTURE(SAND, p, 11.0, 0.60);
    }

    // --- pebbles and sand
    vec4 stones = PLAIN, grains = PLAIN;
    if (max(c.beach, c.alpine) > 0.0) stones = CLOSE_PICTURE(PEBBLES, p, 3.6, 0.30);
    if (c.beach > 0.0) grains = CLOSE_PICTURE(SAND, p, 4.3, 0.30);

    // --- colors
    float streaks = steep > 0.0 ? textureLod(noiseMap, vec2(p.x + p.y, fragpos.y * 0.07) / 23.0, log2(max(pixel * 11.0, 1.0))).g : 0.5; // water runs down here
    vec3 rock = rockColor(fragpos, cliff, large.r) * mix(1.0, 0.62, smoothstep(0.52, 0.75, streaks) * smoothstep(0.30, 0.70, medium.r) * steep);
    vec3 scree = mix(rock, vec3(0.185, 0.175, 0.162), 0.5) * 2.0 * stones.r;
    rock *= max(1.0 + 2.2 * (faces.r - 0.5) + 2.4 * (chips.r - 0.5), 0.15);
    rock = mix(rock, c.grass * 0.8, 0.45 * smoothstep(0.02, 0.16, ledge) * (1.0 - c.alpine)); // moss

    vec3 grass = c.grass * (0.25 + 1.5 * blades.r) * (0.45 + 1.1 * tufts.r);

    vec3 sand = mix(vec3(0.36, 0.300, 0.200), vec3(0.48, 0.410, 0.285), fine.r) * 2.0 * grains.r;
    vec3 shingle = mix(vec3(0.150, 0.145, 0.140), vec3(0.330, 0.300, 0.260), medium.r) * 2.0 * stones.r;
    // stones lie at the water and in some places on the whole beach
    float stony = max(c.stony, smoothstep(0.7, 0.0, altitude + c.breakup * 0.8) * 0.75);
    stony = over(stony, 0.35 + 0.3 * grains.g, stones.g);
    sand = mix(sand, shingle, stony);
    sand *= mix(0.45, 1.0, smoothstep(0.1, 1.1, altitude + c.breakup * 0.8)); // wet

    // --- where they are
    float alpine = over(c.alpine * 0.85, blades.g, stones.g);
    float beach  = over(c.beach, mix(tufts.g, blades.g, 0.5), mix(grains.g, stones.g, stony) * 0.6);
    steep = over(steep, mix(tufts.g, blades.g, 0.4), mix(faces.g, chips.g, 0.4));

    vec3 albedo = mix(mix(mix(grass, scree, alpine), sand, beach), rock, steep);
    albedo = mix(albedo, SNOW * (0.92 + 0.16 * drifts.r), snowy);

    // --- villages
    vec3 traces = villageTraces(p, widest);
    float trodden = max(traces.b, traces.g * 0.45) * 0.85 * smoothstep(-0.2, 0.4, altitude);
    if (trodden > 0.0) stones = CLOSE_PICTURE(PEBBLES, p, 1.7, 0.15);
    vec3 gravel = mix(vec3(0.20, 0.165, 0.125), vec3(0.31, 0.27, 0.22), fine.g) * (0.45 + 1.1 * stones.r);
    trodden = over(trodden, 0.6 * blades.g, stones.g);
    if (winter > 0.0) gravel = mix(gravel, SNOW * vec3(0.70, 0.68, 0.66) * (0.88 + 0.24 * stones.r), 0.90 * snowCover(altitude)); // packed snow
    albedo = mix(albedo, gravel, trodden);
    light *= vec2(villageShadow(fragpos + N * 0.12), 1.0 - 0.60 * traces.g * traces.g);

    // --- race tracks: dirt that many wheels have dug up, with some grass left at the edges
    int circuit;
    float toMiddle = toCircuit(p, circuit), dug = 0.0;
    if (circuit >= 0){
        dug = smoothstep(CIRCUIT_HALF + 0.7, CIRCUIT_HALF - 0.9, toMiddle + (fine.g - 0.5) * 2.4 + (blades.g - 0.5) * 0.9);
        if (dug > 0.0){
            vec4 clods = CLOSE_PICTURE(PEBBLES, p, 1.15, 0.09), lumps = CLOSE_PICTURE(ROCK, p.yx, 5.3, 0.45);
            // the wheels leave streaks that follow the track
            float across = toMiddle + (medium.g - 0.5) * 1.8, far = smoothstep(0.35, 0.10, widest);
            float streaks = texture(noiseMap, vec2(across * 0.31, dot(p, vec2(0.0043, 0.0031)))).g * 0.6 + texture(noiseMap, vec2(across * 0.83, dot(p, vec2(0.0071, -0.0052)))).r * 0.4;
            streaks = mix(0.5, streaks, far);
            float ruts = 0.75 * smoothstep(0.60, 0.10, abs(across - 1.0)) + 0.45 * smoothstep(0.5, 0.1, abs(toMiddle - 2.7 + (fine.r - 0.5)));
            vec3 mud = mix(vec3(0.190, 0.128, 0.078), vec3(0.325, 0.238, 0.152), clamp(medium.r * 0.6 + fine.g * 0.5 + streaks * 0.9 - 0.55, 0.0, 1.0));
            clods = mix(PLAIN, clods, 0.30 + 0.55 * smoothstep(0.50, 0.75, fine.r)); // loose stones in some places
            mud *= 2.0 * mix(0.5, clods.r, 0.85) * mix(1.0, 2.0 * lumps.r, 0.55);
            mud *= 1.0 - 0.32 * clamp(ruts, 0.0, 1.0);
            mud *= 1.0 - 0.35 * wet;
            if (winter > 0.0) mud = mix(mud, SNOW * vec3(0.72, 0.70, 0.68) * (0.80 + 0.4 * clods.r), snowCover(altitude) * (0.80 - 0.45 * clamp(ruts, 0.0, 1.0)));
            mud = mix(mud, vec3(0.62, 0.61, 0.58), 0.80 * circuitChalk(p, circuit, 0.5 * widest + 0.01) * smoothstep(0.25, 0.6, clods.r + 0.25));
            albedo = mix(albedo, mud, dug);
            stones = mix(stones, clods, dug);
            trodden = max(trodden, dug);
            snowy *= 1.0 - 0.8 * dug;
        }
    }

    albedo *= 1.0 - 0.30 * wet * (1.0 - snowy);

    // --- small bumps
    float plain = (1.0 - steep) * (1.0 - snowy);
    vec2 flatSlope = ((fine.ba - 0.5) + (medium.ba - 0.5) * 0.8) * 0.45 * (1.0 - 0.7 * max(snowy, beach))
                   + snowy * (drifts.ba - 0.5) * 0.40
                   + plain * mix(mix((blades.ba - 0.5) * 0.45 + (tufts.ba - 0.5) * 0.55, (stones.ba - 0.5) * 0.9, max(alpine, trodden)),
                                 mix((grains.ba - 0.5) * 0.30, (stones.ba - 0.5) * 0.9, stony), beach);
    vec2 cliffSlope = ((faces.ba - 0.5) * 1.5 + (chips.ba - 0.5) * 1.0) * (1.0 - 0.6 * snowy);
    vec3 detail = vec3(flatSlope.x, 0.0, flatSlope.y) * (1.0 - steep)
                + vec3(cliffSlope.x * side.y, cliffSlope.y, cliffSlope.x * side.x) * steep * 1.3;
    vec3 n = normalize(N - detail);

    // --- light
    float sun = max(dot(n, sunDirection), 0.0) * light.r;
    vec3 ambient = skyAmbient * (0.55 + 0.45 * n.y) * light.g;
    vec3 bounce = fromGround(vec3(0.16, 0.13, 0.09), altitude) * max(0.0, 0.6 - 0.6 * dot(n, sunDirection) * lightStrength) * light.g;
    vec3 col = albedo * (sunColor * sun + ambient + bounce + beamLight(fragpos, n)
                         + LAMP_COLOR * traces.r * lampsOn() * 0.55);

    // single crystals that mirror the sun
    if (snowy > 0.5 && pixel < 0.03 && sun > 0.0){
        vec3 V = normalize(camPos - fragpos);
        vec3 r = fract(floor(p * 42.0).xyx * vec3(0.1031, 0.1030, 0.0973));
        r += dot(r, r.yzx + 33.33);
        r = fract((r.xxy + r.yzz) * r.zyx);
        col += sunColor * sun * 0.9 * smoothstep(0.985, 1.0, dot(normalize(r - 0.5), V)) * smoothstep(0.03, 0.01, pixel);
    }

    if (haze) col = applyHaze(reflectedFog(col, fragpos, camPos), camPos, fragpos, 900.0);
    fragcol = vec4(col, 1.0);
}
