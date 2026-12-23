#include "Things.h"
#include "Vec.h"

namespace person {

Seen Things::Look (const Solids &around, const Vec &eye, const Vec &dir, double far) const
{
	Seen s;
	s.dist = around.Ray (eye, dir, far, &s.body);
	if (s.dist < 0) return s;
	s.at = eye + dir * s.dist;
	const Vec p = Unapply (around.At (s.body), s.at);
	double best = 1e30;
	for (size_t i = 0; i < all.size (); i++) {
		const Thing &t = all[i];
		if (!t.on || t.body != s.body || s.dist > t.reach || p.x < t.lo.x || p.y < t.lo.y || p.z < t.lo.z || p.x > t.hi.x || p.y > t.hi.y || p.z > t.hi.z) continue;
		const double v = (t.hi.x - t.lo.x) * (t.hi.y - t.lo.y) * (t.hi.z - t.lo.z);
		if (v < best) best = v, s.thing = (int)i;
	}
	return s;
}

} // namespace person
