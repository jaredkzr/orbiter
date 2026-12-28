// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Auto-exposure: luminance histogram of the scene and adapted exposure

const int HIST_BINS = 256;

// the metering's parameters (PostFX AdaptParams; the histogram reads its range)
layout(push_constant) uniform Params {
	float dt;          // time since the last frame [s]
	float key;         // metered luminance mapped to this value
	float minLogExp;   // exposure limits (log2)
	float maxLogExp;
	float lowPct;      // metering window (fractions of the weighted samples)
	float highPct;
	float speedUp;     // adaptation rates [1/s] towards brighter and darker scenes
	float speedDown;
	float strength;    // fraction of the luminance difference compensated
	float darkLogLum;  // samples below this (log2) count as black
	float minLitFrac;  // lit fraction of the image needed to ignore the black
	float flameFrac;   // fraction of the image's samples left out as flames: the brightest (0: none)
	float logLumMin;   // log2 luminance of bin 1 (bin 0: darker): -40
	float logLumRange; // of bins 1 .. HIST_BINS - 1: 68 stops
	float rangeStops;  // > 0: samples this many stops below the brightest (the 98th percentile) count as black too: below what one exposure shows
	float arithmetic;  // 1: the window's mean luminance, as a reflected-light meter integrates the light (K = 12.5); 0: the mean of its log
	float subjectLogLum; // the camera: the focused vessel's incident-light reading (log2, as a luminance: Scene::MeterSubject)
	float subjectWeight; // how far it, not the frame's mean, sets the exposure (0..1: its size on the screen)
	float invPreExp;     // 1 / the camera's pre-exposure: the scene image holds P times the light (M3; 1: none)
	float nightBias;     // the picture style: the key lower by this many stops per stop the metered light lies below EV100 10 (at most 12 stops counted)
	float veilX, veilY, veilZ; // the camera: the Sun's direction (view space) for the lens's stray light (veil.glsl)
	float veilK;               // its strength (0: none)
	float invProjX, invProjY;  // 1 / the projection's x and y factors
	float sunU, sunV;          // the Sun on the screen (texture coordinates; sunU < -1: not in front of the camera)
	float litWhite;            // lit surfaces in a dark picture are shown at most at this share of white (log2)
	float litNight;            // how far that rule holds: outside, by night, near the ground (0: not at all)
	float litSun;              // ... and outside in the sunlight, where most of the picture is dark
	float litLamps;            // the brightest share of the picture taken for lamps, windows and glints, not surfaces
	float litPart;             // the share of all that lamps light below which a surface counts less
	float sunCap;              // the Sun in the view: the exposure (log2) it is held to (maxLogExp: none), as far as
	float sunShut;             // it may close it: by this many stops below what the picture asks for
	float sunOpen;             // ... but at most this many stops over sunCap (0: held to sunCap itself)
	float cabinExp;            // in a cockpit: the exposure its displays and lamps were drawn for (PostFX::cabinExp; 0: none)
	float cabinLit;            // and what the light falling on the ship can make of its inside (luminance, scene units)
	float balance;             // the balanced picture (PostFX::Look), how far it holds (0: not)
	float openRate;            // the exposure opens by so many stops a second at most (0: no limit)
	float brightPull;          // a bright place more than BRIGHT stops over mid-grey takes the exposure down by this share of the stops over
	float litOver;             // lit surfaces by night this many stops over litWhite (in the sunlight 1.5 with the balanced picture)
	float lifted;              // 1: faint flames are drawn brighter than they are (histogram.comp)
} pc;

struct ExposureState {
	float logExposure; // adapted exposure (log2)
	float avgLogLum;   // metered scene luminance (log2), for diagnostics
	float sunSeen;     // how much of the Sun's light the picture shows where it stands (0: something in front of it, 1: free, or off the screen)
	float sunPeak;     // the brightest pixel there (scene units), for the lens's ghosts
	float slow;        // the balanced picture: the exposure asked for, without what lasts less than a moment (log2)
	float since;       // for how long it has been asked for anything else [s]
	float count;       // frames metered (mod 65536)
	float opening;     // the exposure opens by so many stops a second
	float darkLift;    // a lit surface in a dark picture sets the exposure: the print keeps the dark readable (0..1, tonemap.frag)
};
