// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Reactive mask of a cockpit's displays: where what they show differs from
// the last frame's, the temporal filters take this frame (a digit that
// changes does not move: its trail stayed in their history). Drawn over the
// display's own geometry (mesh.vert); the scene's colour is left alone

#version 450

layout(set = 1, binding = 0) uniform sampler2D shown;
layout(set = 2, binding = 0) uniform sampler2D before; // (in the last frame)

layout(location = 2) in vec2 vUV;

layout(location = 0) out vec4 outColor; // (not written)
layout(location = 1) out float outReactive;

void main ()
{
	// this pixel and those about it: the history is read with a filter some pixels wide
	vec2 dx = dFdx (vUV), dy = dFdy (vUV);
	float d = 0.0;
	for (int y = -1; y <= 1; y++)
		for (int x = -1; x <= 1; x++) {
			vec2 uv = vUV + dx * float (x) + dy * float (y);
			vec3 a = sqrt (textureLod (shown, uv, 0.0).rgb), b = sqrt (textureLod (before, uv, 0.0).rgb);
			vec3 e = abs (a - b);
			d = max (d, max (e.r, max (e.g, e.b)));
		}
	if (d < 0.02) discard;
	outColor = vec4 (0.0);
	outReactive = smoothstep (0.02, 0.10, d);
}
