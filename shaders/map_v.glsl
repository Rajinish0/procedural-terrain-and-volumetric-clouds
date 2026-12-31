#version 430 core

// the round map, see MiniMap

layout (location = 0) in vec2 aAt;    // on the map, from its middle
layout (location = 1) in vec2 aLocal; // from the middle of the shape
layout (location = 2) in vec2 aSize;  // half of it
layout (location = 3) in vec4 aColor;
layout (location = 4) in float aShape;
layout (location = 5) in float aLimit; // what is further away from the middle of the map is cut off

uniform mat4 proj;
uniform vec2 middle; // of the map on the screen

out vec2 at;
out vec2 local;
flat out vec2 size;
flat out vec4 color;
flat out int shape;
flat out float limit;

void main(){
    at = aAt;
    local = aLocal;
    size = aSize;
    color = aColor;
    shape = int(aShape + 0.5);
    limit = aLimit;
    gl_Position = proj * vec4(middle + aAt, 0.0, 1.0);
}
