// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The picture's meter: a luminance histogram of the scene and what exposure it asks for. The exposure itself is
// worked out before the frame is drawn, from the light at the place (Exposure.h); the meter corrects it

const int HIST_BINS = 256;

// the metering's parameters (PostFX AdaptParams; the histogram reads its range)
layout(push_constant) uniform Params {
	float dt;          // time since the last frame [s]
	float key;         // metered luminance mapped to this value
	float minLogExp;   // what may be asked for (log2)
	float maxLogExp;
	float lowPct;      // metering window (fractions of the weighted samples)
	float highPct;
	float darkLogLum;  // samples below this (log2) count as black
	float minLitFrac;  // lit fraction of the image needed to ignore the black
	float flameFrac;   // fraction of the image's samples left out as flames: the brightest (0: none)
	float logLumMin;   // log2 luminance of bin 1 (bin 0: darker): -40
	float logLumRange; // of bins 1 .. HIST_BINS - 1: 68 stops
	float rangeStops;  // samples this many stops below the brightest (the 98th percentile) count as black too: below what one exposure shows
	float invPreExp;   // 1 / the camera's pre-exposure: the scene image holds P times the light (M3; 1: none)
	float nightBias;   // the picture style: the key lower by this many stops per stop the metered light lies below EV100 10 (at most 12 stops counted)
	float veilX, veilY, veilZ; // the camera: the Sun's direction (view space) for the lens's stray light (veil.glsl)
	float veilK;               // its strength (0: none)
	float invProjX, invProjY;  // 1 / the projection's x and y factors
	float sunU, sunV;          // the Sun on the screen (texture coordinates; sunU < -1: not in front of the camera)
	float litWhite;            // lit surfaces in a dark picture are shown at most at this share of white (log2)
	float litNight;            // how far that rule holds: outside, by night, near the ground or a ship (0: not at all)
	float litLamps;            // the brightest share of the picture taken for lamps, windows and glints, not surfaces
	float litPart;             // the share of all that lamps light below which a surface counts less
	float litOver;             // lit surfaces by night this many stops over litWhite
	float cabinExp;            // in a cockpit: the exposure its displays and lamps are drawn for (PostFX::cabinExp; 0: none)
	float cabinLit;            // and what the light falling on the ship can make of its inside (luminance, scene units)
	float brightPull;          // a bright place more than BRIGHT stops over mid-grey takes the exposure down by this share of the stops over
	float lifted;              // 1: faint flames are drawn brighter than they are (histogram.comp)
	float logExposure;         // the exposure of this frame (log2)
	float snap;                // 1: the first frames, another place: at once
} pc;

struct ExposureState {
	float logExposure; // the exposure of the frame metered (log2)
	float avgLogLum;   // metered scene luminance (log2), for diagnostics
	float sunSeen;     // how much of the Sun's light the picture shows where it stands (0: something in front of it, 1: free, or off the screen)
	float sunPeak;     // the brightest pixel there (scene units), for the lens's ghosts
	float slow;        // the exposure asked for, without what lasts less than a moment (log2): read back by the CPU (Exposure.h)
	float since;       // for how long it has been asked for anything else [s]
	float count;       // frames metered (mod 65536)
};
