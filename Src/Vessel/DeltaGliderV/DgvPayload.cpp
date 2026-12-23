// A payload of the DeltaGlider V's bay: a box with the mass, size and mesh its file gives (PayloadFile in the class's
// cfg: Config/DeltaGliderV/Payloads). It hangs in the bay by its attachment; released, it flies on its own.
// Its origin is its centre of mass, z towards the ship's nose.
#include "Orbitersdk.h"
#include "PayloadBay.h"
#include <cmath>
#include <fstream>
#include <sstream>

class DgvPayload : public VESSEL4 {
public:
	DgvPayload (OBJHANDLE h, int fm) : VESSEL4 (h, fm) {}
	void clbkSetClassCaps (FILEHANDLE cfg) override;
};

void DgvPayload::clbkSetClassCaps (FILEHANDLE cfg)
{
	char path[256] = "";
	std::string err = "no PayloadFile in the class's cfg";
	osys::PayloadType p;
	if (oapiReadItem_string (cfg, (char*)"PayloadFile", path)) {
		std::ifstream f (path);
		std::stringstream ss; ss << f.rdbuf ();
		if (!f) err = std::string ("cannot open ") + path;
		else osys::LoadPayload (ss.str (), p, err);
	}
	if (p.id.empty ()) {
		oapiWriteLogV ("DgvPayload: %s: %s", GetClassName (), err.c_str ());
		SetEmptyMass (100); SetSize (1);
		CreateAttachment (true, _V(0,0,0), _V(0,-1,0), _V(0,0,1), "DGVBAY");
		return;
	}
	const osys::PayloadBox b = osys::BodyBox (p);
	const double X = 2 * b.half, Y = b.y1 - b.y0, Z = b.u1 - b.u0, ahead = p.cg - b.u0, behind = ahead - Z;
	SetEmptyMass (p.mass);
	SetSize (0.5 * std::sqrt (X * X + Y * Y + Z * Z));
	SetPMI (_V((Y * Y + Z * Z) / 12, (X * X + Z * Z) / 12, (X * X + Y * Y) / 12));
	SetCrossSections (_V(Y * Z, X * Z, X * Y));
	SetRotDrag (_V(0.5, 0.5, 0.5));
	const double k = p.mass * 9.81 / (4 * 0.005), d = 2 * std::sqrt (k * p.mass / 4);     // it stands 5 mm deep on Earth
	const double h = 0.5 * Y;
	const TOUCHDOWNVTX td[8] = {
		{_V(0, -h, ahead), k, d, 0.6, 0.6}, {_V(-b.half, -h, behind), k, d, 0.6, 0.6}, {_V(b.half, -h, behind), k, d, 0.6, 0.6},
		{_V(-b.half, -h, ahead), k, d, 0.6, 0.6}, {_V(b.half, -h, ahead), k, d, 0.6, 0.6},
		{_V(0, h, ahead), k, d, 0.6, 0.6}, {_V(-b.half, h, behind), k, d, 0.6, 0.6}, {_V(b.half, h, behind), k, d, 0.6, 0.6}
	};
	SetTouchdownPoints (td, 8);
	if (!p.mesh.empty ()) AddMesh (oapiLoadMeshGlobal (p.mesh.c_str ()));
	CreateAttachment (true, _V(0,0,0), _V(0,-1,0), _V(0,0,1), "DGVBAY");
	SetEnableFocus (false);                                 // (nothing to fly; F3 would list it)
}

DLLCLBK VESSEL *ovcInit (OBJHANDLE h, int fm) { return new DgvPayload (h, fm); }
DLLCLBK void ovcExit (VESSEL *v) { delete (DgvPayload*)v; }
