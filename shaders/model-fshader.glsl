#version 430 core

#include "common.glsl"

in vec2 texCoord;
in vec3 paint;
in vec3 normal;
in vec3 toCam;
in vec3 position;
out vec4 fcol;

uniform sampler2D texture_diffuse1;
uniform float opacity = 1.0;
uniform bool painted = false; // the floats
uniform vec3 lampPos[3];   // position lights of the airplane
uniform vec3 lampColor[3];

// Motion blur: a fast part is drawn several times along its way,
// and every pixel shows only one of these moments
uniform int blurSteps = 1;
uniform int blurStep = 0;
uniform float blurSeed = 0.0;

void main()
{
	if (blurSteps > 1){
		vec2 p = gl_FragCoord.xy + 5.588238 * blurSeed;
		float noise = fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
		if (int(noise * float(blurSteps)) != blurStep)
			discard;
	}

	vec4 tcol = painted ? vec4(1.0) : texture(texture_diffuse1, texCoord);
	float finAlpha = tcol.a * opacity;
	if (finAlpha < 0.5)
		discard;

	vec3 N = normalize(normal);
	vec3 V = normalize(toCam);
	vec3 albedo = painted ? paint : pow(tcol.rgb, vec3(2.2));

	vec3 light = sunColor * max(dot(N, sunDirection), 0.0) + skyAmbient * (0.75 + 0.35 * N.y);
	light += beamLight(position, N);
	for (int i = 0; i < 3; ++i){
		vec3 d = lampPos[i] - position;
		light += lampColor[i] * 0.05 / (dot(d, d) + 0.05);
	}
	vec3 col = albedo * light;

	// glossy paint
	float fresnel = 0.04 + 0.5 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
	vec3 R = reflect(-V, N);
	col += skyColor(R) * fresnel * (0.5 + 0.5 * N.y);
	col += sunColor * pow(max(dot(R, sunDirection), 0.0), 60.0) * 0.5;

	fcol = vec4(col, finAlpha);
}
