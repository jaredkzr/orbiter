// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// What surrounds a star (starglow.frag): the whole view, at the depth of the
// star's near side

#version 450

layout(push_constant) uniform Draw {
	vec4 ax, ay, az, centre, colour, proj, prm, jet;
} draw;

layout(location = 0) out vec2 vNdc;

void main ()
{
	vNdc = vec2 ((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2) * 2.0 - 1.0;
	gl_Position = vec4 (vNdc, draw.prm.x, 1.0);
}
