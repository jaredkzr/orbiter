// DeltaGlider V: the engine throats' heat and light (Src/Vessel/DeltaGliderV/DgvGlow.h)
#include <catch2/catch_all.hpp>
#include "DgvGlow.h"
using namespace dgvglow;

TEST_CASE ("one long step gives what many short ones do")
{
	double a = COLD, b = COLD;
	for (int i = 0; i < 1000; i++) a = Step (a, 1, 0.01);
	b = Step (b, 1, 10);
	CHECK (a == Catch::Approx (b).margin (0.01));
	CHECK (Step (HOT, 0, 1e6) == Catch::Approx (COLD));
	CHECK (Step (COLD, 1, 1e6) == Catch::Approx (HOT));
}

TEST_CASE ("it warms faster than it cools, and part throttle is cooler")
{
	CHECK (Step (COLD, 1, 5) - COLD > HOT - Step (HOT, 0, 5));
	CHECK (Step (COLD, 0.2, 1e6) < HOT - 100);
	CHECK (Step (500, 0.3, 0) == Catch::Approx (500));
}

TEST_CASE ("dark when cold, red first, brighter and yellower with heat")
{
	float c[3], r[3], h[3];
	Light (COLD, c); Light (900, r); Light (HOT, h);
	CHECK (c[0] == 0);
	CHECK (r[0] > 4 * r[1]);
	CHECK (r[1] > r[2]);
	CHECK (h[0] > 20 * r[0]);
	CHECK (h[1] / h[0] > r[1] / r[0]);
	CHECK (h[0] > 0.1); CHECK (h[0] < 2);  // (a touch of heat: a lit panel's brightness at most)
}
