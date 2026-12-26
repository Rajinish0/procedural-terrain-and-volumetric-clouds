#version 430 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 normalC;
layout(location = 2) in vec3 inptexCoord; // or the color, for what is painted and has no texture

uniform mat4 model;
uniform mat4 view;
uniform mat4 proj;
uniform vec4 planeNorm;

out vec2 texCoord;
out vec3 paint;
out vec3 normal;
out vec3 toCam;
out vec3 position;

void main()
{
	vec4 worldPos = model * vec4(aPos, 1.0);
	gl_ClipDistance[0] = dot(worldPos, planeNorm);
	gl_Position = proj * view * worldPos;
	texCoord = inptexCoord.xy;
	paint = inptexCoord;
	position = worldPos.xyz;
	normal = inverse(transpose(mat3(model))) * normalC;
	toCam = -transpose(mat3(view)) * view[3].xyz - worldPos.xyz;
}
