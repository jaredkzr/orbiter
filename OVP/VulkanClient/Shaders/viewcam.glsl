// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// A vessel's outside camera (ViewCamera): its picture and its exposure

layout(push_constant) uniform Params {
	float dt;      // time since the last picture [s]; < 0: another camera, adapt at once
	float minLog;  // exposure limits (log2)
	float maxLog;
	float key;     // the metered light is shown at this level
} pc;

layout(set = 0, binding = 0) uniform sampler2D scene;
