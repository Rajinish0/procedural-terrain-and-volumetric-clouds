// Which material the ground is made of, and its color. For the terrain and everything that has to
// match it: the grass and the rocks

uniform sampler2DArray ground; // see Ground::paint
uniform sampler2D noiseMap;

const float GRASS = 0.0, ROCK = 1.0, PEBBLES = 2.0, SAND = 3.0; // Ground::Layer

struct Cover{
    float breakup;  // makes the borders irregular
    float wood;     // 0..1 each. This one is the same as Forest::density
    float dry;
    float alpine;   // the grass gives way to scree
    float beach;
    float snow;
    float stony;    // pebbles instead of sand
    vec3 grass;     // color
};

// large, medium, fine: the noise texture at p / 310, p.yx / 71 and p / 13. up: y of the normal
Cover coverAt(vec4 large, vec4 medium, vec4 fine, float altitude, float up){
    Cover c;
    c.breakup = (medium.r - 0.5) * 0.7 + (fine.r - 0.5) * 0.35;
    c.wood    = smoothstep(0.44, 0.54, large.r + c.breakup * 0.40) * smoothstep(52.0, 28.0, altitude);
    c.dry     = smoothstep(0.50, 0.85, large.g + c.breakup * 0.3);
    c.alpine  = smoothstep(36.0, 64.0, altitude + c.breakup * 24.0);
    c.beach   = smoothstep(2.3, 0.9, altitude + c.breakup * 2.6);
    c.snow    = snowCover(altitude + c.breakup * 26.0) * smoothstep(0.50 - 0.10 * winter, 0.70 - 0.08 * winter, up + c.breakup * 0.12);
    if (winter > 0.0){
        c.snow *= 1.0 - 0.42 * c.wood * smoothstep(0.56, 0.80, fine.g); // less below the trees
        c.snow *= smoothstep(0.15, 0.80, altitude + c.breakup * 0.9);   // the waves wash it away
    }
    c.stony   = smoothstep(0.42, 0.62, medium.g + (fine.g - 0.5) * 0.5);

    c.grass = mix(vec3(0.060, 0.096, 0.026), vec3(0.094, 0.134, 0.044), saturate(medium.g * 0.9 + fine.r * 0.4 - 0.15));
    c.grass = mix(c.grass, vec3(0.052, 0.098, 0.034), smoothstep(0.55, 0.75, fine.g) * 0.6);      // clover
    c.grass = mix(c.grass, vec3(0.215, 0.180, 0.078), c.dry * 0.85);
    c.grass = mix(c.grass, vec3(0.120, 0.104, 0.048), smoothstep(18.0, 46.0, altitude + c.breakup * 14.0) * 0.55); // heath
    c.grass = mix(c.grass, vec3(0.050, 0.058, 0.026) * (0.65 + 0.7 * fine.g), c.wood * 0.85);     // moss and needles
    c.grass = mix(c.grass, vec3(0.150, 0.122, 0.066), 0.65 * smoothstep(0.1, 0.6, winter)); // withered
    return c;
}

vec3 rockColor(vec3 p, vec4 noise, float strata){
    vec3 rock = mix(vec3(0.080, 0.080, 0.081), vec3(0.198, 0.186, 0.170), saturate(noise.r * 1.1 - 0.05));
    return rock * mix(0.84, 1.12, 0.5 + 0.5 * sin(p.y * 0.55 + strata * 9.0 + noise.r * 3.0));
}

// At a border both materials are there, and the one that is higher at that point is on top.
// amount: how much of b there should be on average
float over(float amount, float heightA, float heightB){
    return smoothstep(0.30, 0.70, amount + (heightB - heightA) * 1.6 * amount * (1.0 - amount));
}
