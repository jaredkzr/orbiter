// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// How far the buildings of the procedural cities are drawn in full
// (building.glsl) and from where on as plain boxes (cityfar.glsl): each one
// changes over at a distance of its own, the same in both

/// h: the building's height [m]; cut: its number (0-1); limit: how far those
/// under 10 m and the higher ones are drawn in full [m] (frame.city[1].w,
/// [2].w: CityFar; 0: no far buildings). (Little changes for a small change of
/// the height: the two sides do not know it to the same decimetre)
float CityReach (float h, float cut, vec2 limit)
{
	return mix(0.6, 1.0, cut) * mix(limit.x, limit.y, clamp((h - 11.0) / 5.0, 0.0, 1.0));
}
