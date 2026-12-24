// The cabin's fittings (dgvp_shades.msh, dgvp_fit.msh; DgvFitMesh.h): a pleated shade in every window, two tinted visors over
// the panel, and the pilot's seat, which slides, rises and leans back by the rockers of its panel, the eye with it.
#pragma once
#include "Orbitersdk.h"
#include "DgvFitMesh.h"
#include <memory>
#include <string>
#include <cstdlib>
#include <vector>

class DgvFit {
public:
	explicit DgvFit (VESSEL4 &ship) : ship (ship) {}
	void Create (UINT seatMesh);                        // meshes and animations (clbkSetClassCaps)
	void Show (bool on);                                // in the 3D cockpit; shades that are down are seen from outside too
	void VisualCreated (VISHANDLE vis) { visual = vis; Cloths (true); }
	void VisualDestroyed () { visual = nullptr; }

	// what can be taken hold of. Numbers: the shades, the visors, the rockers' halves (forward/up/upright, then the other), the button
	enum { SHADES = 0, VISORS = dgvfit::NSHADE, ROCKERS = VISORS + 2, REST = ROCKERS + 6, NTHING };
	void Quad (int i, VECTOR3 q[4]) const;              // where it is now: top left, top right, bottom left, bottom right
	int Look (const VECTOR3 &eye, const VECTOR3 &dir, double &dist) const;   // the thing a ray meets first, within dist (-1: none)
	bool Near (int i, const VECTOR3 &eye) const;        // within an arm's length
	std::string Words (int i) const;
	void Grab (int i) { hand = i, handFor = 0; }
	void LetGo ();                                      // (a short click on a shade or visor: all the way, up or down)
	int Hand () const { return hand; }
	void Step (double dt, const VECTOR3 &eye, const VECTOR3 &dir);   // dt: the pilot's time; the pointer's ray: what is held follows it

	// the seat: slide [m, + ahead], height [m], recline [rad] from upright as built
	enum { SLIDE, HEIGHT, RECLINE };
	double Seat (int i) const { return seat[i]; }
	VECTOR3 SeatShift () const { return _V(0, seat[HEIGHT], seat[SLIDE]); }   // of its pan and arms
	VECTOR3 EyeShift () const;                          // of the pilot's eye
	double Shade (int i) const { return shade[i]; }     // 0 up .. 1 down
	double Visor (int i) const { return visor[i]; }     // 0 stowed .. 1 hanging straight down
	double Closed () const;                             // the windows' share that the shades close
	bool Set (const std::string &name, double value);   // (scripts: shade:L0, visor:L, seat:slide)
	bool Get (const std::string &name, double &value) const;

	void Save (FILEHANDLE scn) const;                   // SEAT, VISORS, SHADES; nothing where all is as built
	bool ParseLine (const char *line);

private:
	struct Vertex { double u, t, d, across; VECTOR3 n; };  // of a shade's quadrangle; its normal along (across, down, in)
	struct Cloth { UINT group; bool bar; std::vector<Vertex> v; std::vector<NTVERTEX> now; };
	void Measure (int i);
	void Cloths (bool all);
	bool Meets (int i, const VECTOR3 &eye, const VECTOR3 &dir, VECTOR3 &at, double &dist) const;   // a shade's plane
	double Roll (int i) const { return ROLLED + (1 - ROLLED) * shade[i]; }   // how far down its bar is (rolled up it is as thick as its cloth)
	static constexpr double ROLLED = 0.02;
	VESSEL4 &ship;
	UINT shades = 0, fit = 0;
	VISHANDLE visual = nullptr;
	std::vector<Cloth> cloth[dgvfit::NSHADE];
	double shade[dgvfit::NSHADE] = {}, shadeTo[dgvfit::NSHADE] = {}, drawn[dgvfit::NSHADE] = {};
	double visor[2] = {}, visorTo[2] = {}, seat[3] = {}, tilt[3] = {};
	bool resting = false, shown = false;                // the seat on its way back to how it was built
	int hand = -1, motor = 0;
	double handFor = 0, hum = 0;
	UINT animVisor[2] = {}, animSeat[3] = {}, animRock[3] = {}, animRest = 0;
	std::vector<std::unique_ptr<MGROUP_ROTATE>> turns;
	std::vector<std::unique_ptr<MGROUP_TRANSLATE>> slides;
};

// where the seat can go, and how fast
namespace dgvseatmove {
const double LO[3] = {-0.10, -0.05, -4 * RAD}, HI[3] = {0.05, 0.04, 24 * RAD}, RATE[3] = {0.035, 0.022, 9 * RAD};
const VECTOR3 HINGE = {0, 0.360, 5.615};                // the back's, as built (dgv_seat.py)
}
