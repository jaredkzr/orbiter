// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// How far the buildings of the procedural cities are drawn in full
// (building.glsl) and from where on as plain boxes (cityfar.glsl): each one
// changes over at a distance of its own, the same in both

#ifndef CITYREACH_GLSL
#define CITYREACH_GLSL

/// CITY_DARK: 0 by day, 1 with the Sun gone from the city. By night the texture's
/// lights take over from 3 to 6 km up as without the far buildings (CityAltFade)
#define CITY_DARK (frame.city[0].w > 0.5 ? smoothstep(0.06, -0.06, dot(cross(frame.city[2].xyz, frame.city[1].xyz), frame.sunDir.xyz)) : 0.0)

/// h: the building's height [m]; cut: its number (0-1); limit: how far those
/// under 10 m and the higher ones are drawn in full [m] (frame.city[1].w,
/// [2].w: CityFar; 0: no far buildings). (Little changes for a small change of
/// the height: the two sides do not know it to the same decimetre)
float CityReach (float h, float cut, vec2 limit)
{
	return mix(0.6, 1.0, cut) * mix(limit.x, limit.y, clamp((h - 11.0) / 5.0, 0.0, 1.0));
}

/// the hand-off to the night light texture by the camera's altitude above
/// the ground alt [m] (CityField FADE_LO, FADE_HI, TALL_HI; tile_main.glsl
/// CityHandOff): the share of the buildings of the height h, 1 drawn, 0 gone
/// (those under 35 m out over 3 to 6 km, the taller by 8 km, from 5)
float CityAltFade (float h, float alt)
{
	return 1.0 - (h < 35.0 ? smoothstep(3000.0, 6000.0, alt) : smoothstep(5000.0, 8000.0, alt));
}
#endif
