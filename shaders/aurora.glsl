// Northern lights: curtains of light that hang high above the ground. "time" has to be declared before

uniform float auroraStrength;

vec3 aurora(vec3 dir, int steps, float noise){
    if (auroraStrength <= 0.0 || dir.y < 0.03) return vec3(0.0);
    float turn = time * 6.2831853 / 1000.0; // only whole multiples, the time starts again after 1000 seconds
    vec2 ground = dir.xz / (dir.y + 0.05);
    vec3 sum = vec3(0.0);
    for (int i = 0; i < steps; ++i){
        float s = (float(i) + noise) / float(steps); // from the lower edge upwards
        vec2 q = ground * (1.0 + 0.75 * s);

        // several curtains next to each other, folded by slow waves
        float bend = 0.95 * sin(q.x * 0.52 + turn * 9.0) + 0.42 * sin(q.x * 1.31 - turn * 17.0 + 1.0) + 0.17 * sin(q.x * 3.3 + turn * 38.0);
        float k = (q.y + bend) / 2.7 + 0.3, id = floor(k + 0.5);
        float gap = (k - id) * 2.7;
        float width = 0.075 + 0.09 * s;
        float curtain = exp(-gap * gap / (width * width));

        // rays from top to bottom, and parts that are brighter than others
        float rays = 0.52 + 0.28 * sin(q.x * 14.0 + 2.5 * sin(q.x * 2.9 + turn * 21.0) + id * 4.0) + 0.20 * sin(q.x * 37.0 - turn * 90.0 + id * 9.0);
        float alive = smoothstep(-0.45, 0.85, sin(q.x * 0.43 + id * 2.3 + turn * 12.0));
        float height = smoothstep(0.0, 0.07, s) * exp(-s * 3.0);
        vec3 color = mix(vec3(0.10, 1.00, 0.40), vec3(0.50, 0.16, 0.85), smoothstep(0.25, 0.85, s));
        sum += color * curtain * rays * alive * height;
    }
    float distant = smoothstep(0.03, 0.20, dir.y) * smoothstep(9.0, 3.5, length(ground));
    return sum * auroraStrength * distant * 11.0 / float(steps);
}
