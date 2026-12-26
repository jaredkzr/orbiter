// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The ray tracing scene (sets 2 and 3) for shaders that only ask what is in
// a ray's way (rtlight_trace.comp, room_trace.comp). Requires frame.glsl.

layout(set = 2, binding = 0) uniform accelerationStructureEXT tlas;
struct RTInstance { uvec2 vtx, idx; uint firstIndex, tex, flags, owner; vec4 diffuse, emissive, pbr, uv, vel; }; // (rt.glsl)
layout(set = 2, binding = 1, std430) readonly buffer Instances { RTInstance inst[]; };
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer RTFloats { float f[]; };
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer RTUints { uint u[]; };
#include "rtvertex.glsl"
layout(set = 3, binding = 0) uniform sampler2D rtTex[];
const uint RT_ALPHA = 2u; // (rt.glsl)

// a candidate hit on alpha-tested geometry (foliage) is solid where its texture is
bool CandidateSolid (rayQueryEXT q)
{
	RTInstance r = inst[rayQueryGetIntersectionInstanceCustomIndexEXT (q, false) + rayQueryGetIntersectionGeometryIndexEXT (q, false)];
	if ((r.flags & RT_TERRAIN) != 0u) return RTTerrainSolid (rayQueryGetIntersectionFrontFaceEXT (q, false), rayQueryGetIntersectionTEXT (q, false), length (rayQueryGetWorldRayOriginEXT (q)));
	if ((r.flags & RT_ALPHA) == 0u) return true;
	uint prim = uint (rayQueryGetIntersectionPrimitiveIndexEXT (q, false));
	vec2 bc = rayQueryGetIntersectionBarycentricsEXT (q, false);
	vec3 w = vec3 (1.0 - bc.x - bc.y, bc.x, bc.y);
	vec2 uv = vec2 (0.0);
	for (int k = 0; k < 3; k++) {
		uint i = r.firstIndex + prim * 3u + uint (k);
		uint word = RTUints (r.idx).u[i >> 1];
		uv += w[k] * RTVertexUV (r.vtx, r.flags, (i & 1u) != 0u ? word >> 16 : word & 0xffffu);
	}
	return textureLod (rtTex[nonuniformEXT (r.tex)], uv * r.uv.zw + r.uv.xy, 0.0).a >= 0.5;
}
