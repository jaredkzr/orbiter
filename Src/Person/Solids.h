// Solids a person can touch: bodies of triangles, each with a place that may change (a door), and Space, the questions
// a Mover (Mover.h) asks of whatever surrounds it. A ship's rooms are Solids; ground, other ships or several of these
// together can be another Space. No Orbiter. The frame is the user's: metres, y up (against the weight), right- or
// left-handed alike.
#pragma once
#include <memory>
#include <vector>

namespace person {

struct Vec { double x = 0, y = 0, z = 0; };

// a place: v' = R v + t (R by rows)
struct Pose { double R[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; Vec t; };
Pose Turned (const Vec &pivot, const Vec &axis, double angle);   // about an axis through pivot: v cos a + (axis x v) sin a + .. (MGROUP_ROTATE's sense)
Pose Then (const Pose &first, const Pose &then);
Vec Apply (const Pose &p, const Vec &v);
Vec Unapply (const Pose &p, const Vec &v);

class Space {
public:
	virtual ~Space () {}
	// the first surface along a ray (d of length 1) within reach: its distance, -1: none; the body it belongs to
	virtual double Ray (const Vec &o, const Vec &d, double reach, int *body = nullptr) const = 0;
	// the surface nearest to c within r: the way from it to c (length 1) and how deep the ball is in it
	virtual bool Touch (const Vec &c, double r, Vec &away, double &depth) const = 0;
	bool Free (const Vec &c, double r) const { Vec a; double d; return !Touch (c, r, a, d); }
	bool Crossed (const Vec &a, const Vec &b) const;    // something between two points
};

class Solids : public Space {
public:
	Solids ();
	~Solids ();
	Solids (const Solids &) = delete;
	Solids &operator= (const Solids &) = delete;
	int Add (const std::vector<float> &triangles);      // a body: nine numbers a triangle; its number
	void Place (int body, const Pose &pose);
	const Pose &At (int body) const;
	void Solid (int body, bool on);                     // off: as if it were not there
	size_t Triangles () const;
	double Ray (const Vec &o, const Vec &d, double reach, int *body = nullptr) const override;
	bool Touch (const Vec &c, double r, Vec &away, double &depth) const override;
private:
	struct Body;
	std::vector<std::unique_ptr<Body>> bodies;
};

} // namespace person
