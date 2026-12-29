// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Shock waves (ShockWaves.cpp): what its shaders share. The flow's frame:
// x, y across the flow, s along it (downstream), in units of the ship's size

const int FLOW_TILE = 256;    // a flow map's texels across
const int ENV_TILE = 256;     // an envelope map's
const int TILES = 4, TILES_N = 2; // ships at once (2 x 2 in an atlas)
const int CELLS = 32;         // the hull's points taken: 32 x 32 of its flow map
const float FLOW_W = 1.3;     // the flow map's half width
const float ENV_W = 4.0;      // the envelope map's: finer near the axis

// a place across the flow <-> its place in the envelope map (-1 .. 1)
vec2 EnvWarp (vec2 xy) { float r = length (xy); return r > 1e-6 ? xy / r * sqrt (r / ENV_W) : vec2 (0.0); }
vec2 EnvUnwarp (vec2 u) { return u * length (u) * ENV_W; }

struct ShockStats {
	vec4 a;   // the hull's foremost and rearmost s, its widest reach from the middle, the s of its widest part's leading edges
	vec4 b;   // its middle (x, y); -; 1: there is a hull
};
