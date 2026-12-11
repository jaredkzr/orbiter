// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// A vessel definition's airfoil models (aero.airfoils[].model) to and from
// the API's data airfoils (AIRFOILTABLE, AIRFOILFLATPLATE). The JSON keys
// are the aero work's (the Lua create_airfoil_model tables): angles in
// degrees with "Deg" in the key, slopes per radian, linear interpolation by
// default. Used by the exporter and GenericVessel; include only from the
// vessel-definition sources (it pulls in the JSON parser).

#ifndef __VESSELDEFAERO_H
#define __VESSELDEFAERO_H

#include "OrbiterAPI.h"
#include "VesselDef.h"

namespace vdef {

json AirfoilModelJson (const AIRFOILTABLE &t);
json AirfoilModelJson (const AIRFOILFLATPLATE &p);

// A model object: AIRFOILMODEL_TABLE (tbl) or AIRFOILMODEL_FLATPLATE (fp);
// -1 for another type or an error (err says which)
int AirfoilModelFromJson (const json &m, AIRFOILTABLE &tbl, AIRFOILFLATPLATE &fp, std::string &err);

} // namespace vdef

#endif // !__VESSELDEFAERO_H
