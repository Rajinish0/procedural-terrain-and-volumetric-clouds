#version 430 core

// see SeaLife::createMeshes

layout (location = 0) in vec3 aPosition; // z from the nose to the tail, 0..1
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec3 aColor;

const int SPINE = 10;
uniform vec3 spine[SPINE];
uniform vec3 side; // to the right, without the roll
uniform float roll;
uniform float size;
uniform mat4 view;
uniform mat4 proj;
uniform vec4 planeNorm;

out vec3 local;
out vec3 world;
out vec3 normal;
out vec3 color;

// a smooth curve through the points, straight after the last one
void along(float s, out vec3 p, out vec3 tangent){
    float x = s * float(SPINE - 1);
    int i = clamp(int(floor(x)), 0, SPINE - 2);
    float t = min(x - float(i), 1.0);
    vec3 b = spine[i], c = spine[i + 1];
    vec3 a = i > 0 ? spine[i - 1] : 2.0 * b - c, d = i + 2 < SPINE ? spine[i + 2] : 2.0 * c - b;
    p = 0.5 * (2.0 * b + (c - a) * t + (2.0 * a - 5.0 * b + 4.0 * c - d) * t * t + (3.0 * b - a - 3.0 * c + d) * t * t * t);
    tangent = 0.5 * ((c - a) + 2.0 * (2.0 * a - 5.0 * b + 4.0 * c - d) * t + 3.0 * (3.0 * b - a - 3.0 * c + d) * t * t);
    float after = max(x - float(SPINE - 1), 0.0);
    p += tangent * after;
    tangent = normalize(tangent);
}

void main(){
    vec3 p, back;
    along(aPosition.z, p, back);
    vec3 right = normalize(side - back * dot(side, back)), up = cross(back, right);
    right = right * cos(roll) - up * sin(roll);
    up = cross(back, right);

    local = aPosition;
    world = p + (right * aPosition.x + up * aPosition.y) * size;
    normal = right * aNormal.x + up * aNormal.y + back * aNormal.z;
    color = aColor;
    gl_ClipDistance[0] = dot(vec4(world, 1.0), planeNorm);
    gl_Position = proj * view * vec4(world, 1.0);
}
