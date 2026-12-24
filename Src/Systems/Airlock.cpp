// An airlock's two doors (Airlock.h).
#include "Airlock.h"
#include <algorithm>
#include <cmath>

namespace osys {

void Airlock::Step (double dt, const bool on[2], const Air &p)
{
	for (int d : {INNER, OUTER}) {
		const double across = std::fabs (p.lock - (d == INNER ? p.cabin : p.beyond));
		if (!on[d]) target[d] = 0;
		else if (across <= EVEN) target[d] = 1;               // (once open the air is one: it stays so)
		const double step = dt / TIME;
		pos[d] = target[d] > pos[d] ? std::min (target[d], pos[d] + step) : std::max (target[d], pos[d] - step);
	}
}

std::string Airlock::Refusal (Door d, const bool on[2], const double pos[2], const Air &p)
{
	const Door other = d == INNER ? OUTER : INNER;
	if (!(on[other] || pos[other] > 0) || std::fabs (p.beyond - p.cabin) <= SAFE) return {};
	return other == INNER ? "shut the inner door first" : "shut the outer door first";
}

} // namespace osys
