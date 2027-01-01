// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// ======================================================================
// Object info window
// ======================================================================
#include "DlgInfo.h"
#include "Celbody.h"
#include "Psys.h"
#include "Camera.h"
#include "Vessel.h"
#include "UiTheme.h"
#include "Astro.h"
#include "RelTravel.h"
#include "WorldCard.h"
#include "Element.h"
#include "imgui.h"
#include "imgui_extras.h"
#include "IconsFontAwesome6.h"
#include <algorithm>

extern PlanetarySystem *g_psys;
extern Camera *g_camera;
extern Vessel *g_focusobj;

// a number of FloatStr or DistStr with its unit: "12.3k", "N" -> "12.3 kN"
static std::string Si(const char *number, const char *unit) {
	std::string s(*number == ' ' ? number+1 : number); // (the formatters' place for the sign)
	if (s.size() > 2 && s.compare(s.size()-2, 2, "AU") == 0) return s.insert(s.size()-2, " ");
	if (!s.empty() && strchr("kMGT", s.back())) s.insert(s.size()-1, " ");
	else s += ' ';
	return s + unit;
}

DlgInfo::DlgInfo() : ImGuiDialog(ICON_FA_CIRCLE_INFO "  Object information", {753,423}) {
	SetHelp("html/orbiter.chm", "/objinfo.htm");
	// (where the ship is, not always the Sun)
	const Body *here = g_focusobj ? g_focusobj->ElRef() : nullptr;
	SetBody(here ? here : g_psys->GetStar(0));
}

void DlgInfo::AddCbodyNode(const CelestialBody *cbody) {
    ImGuiTreeNodeFlags node_flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
    const std::string name = reltravel::Controller::DisplayName(cbody);
    const bool is_selected = m_Kind == CBODY && m_SelectedTarget == cbody->Name();
    if (is_selected)
        node_flags |= ImGuiTreeNodeFlags_Selected;
    if(cbody->nSecondary()) {
        bool node_open = ImGui::TreeNodeEx(cbody->Name(), node_flags, "%s", name.c_str());
        if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
            SetBody(cbody);
        if(node_open) {
            for (int i = 0; i < cbody->nSecondary(); i++) {
                AddCbodyNode (cbody->Secondary(i));
            }
            ImGui::TreePop();
        }
    } else {
        ImGui::TreeNodeEx(cbody->Name(), node_flags | ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen, "%s", name.c_str());
        if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
            SetBody(cbody);
    }
}

void DlgInfo::DrawTree() {
    for (int i = 0; i < g_psys->nStar(); i++)
        AddCbodyNode (g_psys->GetStar(i));

    if (ImGui::TreeNode("Bases")) {
        for (int i = 0; i < g_psys->nGrav(); i++) {
            Body *obj = g_psys->GetGravObj (i);
            if (obj->Type() != OBJTP_PLANET) continue;
            Planet *planet = (Planet*)obj;
            if (g_psys->nBase(planet) > 0) {
				if(ImGui::TreeNode(planet->Name())) {
					for (int j = 0; j < g_psys->nBase(planet); j++) {
						const Base *base = g_psys->GetBase (planet,j);
						const char *name = base->Name();
						const bool is_selected = m_Kind == BASE && m_SelectedTarget == name;
						ImGuiTreeNodeFlags node_flags = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
						if(is_selected) node_flags |= ImGuiTreeNodeFlags_Selected;
						ImGui::TreeNodeEx(name, node_flags);
						if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
							SetBody(base);
					}
					ImGui::TreePop();
				}
            }
        }
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Ships")) {
        for (int i = 0; i < g_psys->nVessel(); i++) {
            const Vessel *ship = g_psys->GetVessel(i);
            const char *name = ship->Name();
            const bool is_selected = m_Kind == SHIP && m_SelectedTarget == name;
            ImGuiTreeNodeFlags node_flags = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
            if(is_selected) node_flags |= ImGuiTreeNodeFlags_Selected;
            ImGui::TreeNodeEx(name, node_flags | ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen);
            if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
                SetBody(ship);
        }
        ImGui::TreePop();
    }
}

void DlgInfo::DrawInfo() {
    Vessel *vessel = m_Kind != SHIP ? nullptr : g_psys->GetVessel(m_SelectedTarget.c_str(), true);
    if(vessel) {
        DrawInfoVessel(vessel);
        return;
    }
    CelestialBody *cb = m_Kind != CBODY ? nullptr : g_psys->GetGravObj(m_SelectedTarget.c_str(), true);
    if(cb) {
        DrawInfoCelestialBody(cb);
        return;
    }
    Base *base = m_Kind != BASE ? nullptr : g_psys->GetBase(m_SelectedTarget.c_str(), true);
    if(base) {
        DrawInfoBase(base);
        return;
    }
    ImGui::Text("Select an object");
}

void DlgInfo::DrawInfoVessel(Vessel *vessel) {
    ImGuiTableFlags flags = ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
    if(ImGui::BeginAnimatedCollapsingHeader("Designation", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::BeginTable("table Designation", 2, flags))
        {
            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Name");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(vessel->Name());
            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Class");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(vessel->ClassName());
            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Transponder frequency");
                ImGui::TableSetColumnIndex(1);
                float f;
                if (vessel->GetXpdrFreq (f))
                    ImGui::Text("%0.2f MHz", f);
                else
                    ImGui::TextUnformatted("N/A");
            ImGui::EndTable();
        }
        ImGui::EndAnimatedCollapsingHeader();
    }
    if(ImGui::BeginAnimatedCollapsingHeader("Physical parameters", ImGuiTreeNodeFlags_DefaultOpen)) {
        // Total mass, dry mass, propellant mass, mean radius, P. moment of inertias
        if (ImGui::BeginTable("table Physical Parameters", 2, flags))
        {
            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Total mass");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%g kg", vessel->Mass());
            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Dry mass");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%g kg", vessel->EmptyMass());
            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Propellant mass");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%g kg", vessel->FuelMass());
            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Mean radius");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(Si (DistStr (vessel->Size()), "m").c_str());
            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Principal moments of inertia");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("(%4g, %4g, %4g) kg.m²", vessel->PMI().x, vessel->PMI().y, vessel->PMI().z);

            ImGui::EndTable();
        }
        ImGui::EndAnimatedCollapsingHeader();
    }
    if(ImGui::BeginAnimatedCollapsingHeader("Maximum thrust (vacuum)", ImGuiTreeNodeFlags_DefaultOpen)) {
        //Main, retro, hover   
        const THGROUP_TYPE thgrp[3] = {THGROUP_MAIN, THGROUP_RETRO, THGROUP_HOVER};
        const char *thrtype[] = {"Main", "Retro", "Hover"};
        if (ImGui::BeginTable("table Thrusters Group Ratings", 2, flags))
        {
            for (int i = 0; i < 3; i++) {
                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted(thrtype[i]);
                    ImGui::TableSetColumnIndex(1);
                    double th = vessel->GetThrusterGroupMaxth (thgrp[i]);
                    if (th > 0.0) {
                        ImGui::TextUnformatted(Si (FloatStr (th), "N").c_str());
                    } else {
                        ImGui::Text("N/A");
                    }
            }
            ImGui::EndTable();
        }
        ImGui::EndAnimatedCollapsingHeader();
    }

    const Body *ref = vessel->ElRef();
    const Elements *el = vessel->Els();
    if(el && ref && ImGui::BeginAnimatedCollapsingHeader("Osculating elements (ecliptic frame)", ImGuiTreeNodeFlags_DefaultOpen)) {
        //Reference, semi major axis, excentricity, inclination, longitude of AN, longitude of periapsis, mean longitude
        if (ImGui::BeginTable("table Osculating Elements", 2, flags))
        {
            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Reference");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(ref->Name());

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Semi-major axis (a)");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%s m", SciStr (el->a, 5));

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Eccentricity (e)");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%g", el->e);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Inclination (i)");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%0.2f°", el->i*DEG);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Longitude of ascending node");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%0.2f°", el->theta*DEG);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Longitude of periapsis");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%0.2f°", el->omegab*DEG);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Mean longitude");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%0.2f°", el->MeanLng()*DEG);
            ImGui::EndTable();
        }
        ImGui::EndAnimatedCollapsingHeader();
    }

    const SurfParam *sp = vessel->GetSurfParam();
    if(sp && ImGui::BeginAnimatedCollapsingHeader("Surface-relative parameters", ImGuiTreeNodeFlags_DefaultOpen)) {
        //reference, position, altitude, ground speed, vertical speed, heading, pitch, bank
        if (ImGui::BeginTable("table Surface-relative Parameters", 2, flags))
        {
            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Reference");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(sp->ref->Name());

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Position");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%07.3f° %c  %06.3f° %c", fabs(sp->lng)*DEG, sp->lng >= 0.0 ? 'E':'W', fabs(sp->lat)*DEG, sp->lat >= 0.0 ? 'N':'S');

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Altitude");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(Si (DistStr (sp->alt), "m").c_str());

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Ground speed");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(Si (FloatStr (sp->groundspd), "m/s").c_str());

            Vector V (mul (sp->L2H, tmul (vessel->ProxyBody()->GRot(), sp->groundvel_glob)));
            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Vertical speed");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(Si (FloatStr (V.y), "m/s").c_str());

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Heading");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%0.0f°", sp->dir*DEG);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Pitch");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%0.0f°", sp->pitch*DEG);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Bank");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%0.0f° %s", fabs(sp->bank)*DEG, sp->bank >= 0.0 ? "left":"right");

            ImGui::EndTable();
        }
        ImGui::EndAnimatedCollapsingHeader();
    }

   	if (vessel->isInAtmosphere()) {
        if(ImGui::BeginAnimatedCollapsingHeader("Atmospheric parameters", ImGuiTreeNodeFlags_DefaultOpen)) {
            // Temperature, density, pressure
            if (ImGui::BeginTable("table Atmospheric Parameters", 2, flags))
            {
                double T, rho, p;
                vessel->AtmTemperature (T);
                vessel->AtmPressureAndDensity (p, rho);
                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Temperature");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%0.2f K", T);

                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Density");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%0.4g kg/m³", rho);

                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Pressure");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted(Si (FloatStr(p), "Pa").c_str());

                ImGui::EndTable();
            }
            ImGui::EndAnimatedCollapsingHeader();
        }
        if(ImGui::BeginAnimatedCollapsingHeader("Aerodynamic parameters", ImGuiTreeNodeFlags_DefaultOpen)) {
            // Dynamic pressure, true airspeed, mach number, lift, drag, weight, lift/drag ratio, angle of attack
            if (ImGui::BeginTable("table Aerodynamic Parameters", 2, flags))
            {
                double dynp, M, L, D;
                vessel->DynPressure (dynp);
                L = vessel->GetLift();
                D = vessel->GetDrag();
                vessel->MachNumber (M);

                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Dynamic pressure");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted(Si (FloatStr(dynp), "Pa").c_str());

                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("True airspeed");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted(Si (FloatStr(sp->airspd), "m/s").c_str());

                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Mach number");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%g", M);

                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Lift");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted(Si (FloatStr(L), "N").c_str());

                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Drag");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted(Si (FloatStr(D), "N").c_str());

                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Weight");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted(Si (FloatStr(vessel->GetWeight()), "N").c_str());

                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Lift-to-drag ratio");
                    ImGui::TableSetColumnIndex(1);
                    if (D)
                        ImGui::Text("%g", L/D);
                    else
                        ImGui::TextUnformatted("N/A");

                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Angle of attack");
                    ImGui::TableSetColumnIndex(1);
                    if(sp)
                        ImGui::Text("%+0.1f°", -atan2 (sp->groundvel_ship.y, sp->groundvel_ship.z)*DEG);
                    else
                        ImGui::TextUnformatted("N/A");

                ImGui::EndTable();
            }
            ImGui::EndAnimatedCollapsingHeader();
        }
    }

    if (vessel->nDock()) {
        if(ImGui::BeginAnimatedCollapsingHeader("Docking ports", ImGuiTreeNodeFlags_DefaultOpen)) {
            // port 1,2,3...
            if (ImGui::BeginTable("table Docking Ports", 2, flags))
            {
                for(int i = 0;i<vessel->nDock();i++) {
                    char buf[128];
                    if (vessel->GetDockParams(i)->ids)
    					sprintf (buf, "IDS %06.2f ", vessel->GetDockParams(i)->ids->GetFreq());
                    else
                        buf[0]='\0';
                    Vessel *mate = vessel->DockMate (i);
                    if (mate) sprintf (buf+strlen(buf), "Docked to %s", mate->Name());
                    else strcat (buf, "Free");

                    ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::Text("Port %d", i+1);
                        ImGui::TableSetColumnIndex(1);
                        ImGui::TextUnformatted(buf);
                }

                ImGui::EndTable();
            }
            ImGui::EndAnimatedCollapsingHeader();
        }
    }

    if(ImGui::BeginAnimatedCollapsingHeader("State propagation", ImGuiTreeNodeFlags_DefaultOpen)) {
        // update mode, state propagator, subsamples, gravity sources
        if (ImGui::BeginTable("table State Propagation", 2, flags))
        {
            if (vessel->GetStatus() == FLIGHTSTATUS_LANDED) {
                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Update mode");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted("Idle (landed)");
            } else if (vessel->isAttached()) {
                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Update mode");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted("Passive (attached)");
            } else {
                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Update mode");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted("Active (dynamic)");

                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("State propagator");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted(vessel->isOrbitStabilised() ? "Stabilised" : vessel->CurPropagatorStr());

                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Subsamples");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%d", vessel->CurPropagatorSubsamples());

                char cbuf[256];
                cbuf[0] = '\0';
                const GFieldData &gfd = vessel->GetGFieldData();
                for (int i = 0; i < gfd.ngrav; i++) {
                    if (i) strcat (cbuf, ", ");
                    strcat (cbuf, g_psys->GetGravObj(gfd.gravidx[i])->Name());
                }
                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Gravity sources");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted(cbuf);

            }
            ImGui::EndTable();
        }
        ImGui::EndAnimatedCollapsingHeader();
    }
}


void DlgInfo::DrawInfoCelestialBody(CelestialBody *cbody) {
    const Elements *el = nullptr;
    const Planet *planet = nullptr;
    const CELBODY *cb = cbody->GetModuleInterface();

    switch (cbody->Type()) {
    case OBJTP_PLANET:
        planet = (Planet*)cbody;
        el = planet->Els();
        break;
    }

    ImGuiTableFlags flags = ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
    if(ImGui::BeginAnimatedCollapsingHeader("Designation", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::BeginTable("table celbody designation", 2, flags))
        {
            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Name");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(reltravel::Controller::DisplayName(cbody).c_str());

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Primary");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(cbody->ElRef() && cbody->ElRef() != cbody ? reltravel::Controller::DisplayName(cbody->ElRef()).c_str() : "N/A");

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Planetary system");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(reltravel::Controller::SystemName(cbody).c_str());

            ImGui::EndTable();
        }
        ImGui::EndAnimatedCollapsingHeader();
    }
    if(ImGui::BeginAnimatedCollapsingHeader("Overview", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::BeginTable("table celbody overview", 2, flags))
        {
            auto row = [](const std::string &label, const std::string &value, const char *note, bool warn = false) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(label.c_str());
                ImGui::TableSetColumnIndex(1);
                if (warn) ImGui::PushStyleColor(ImGuiCol_Text, ui::Col32(ui::WARNING));
                ImGui::TextUnformatted(value.c_str());
                if (warn) ImGui::PopStyleColor();
                if (*note) { ImGui::SameLine(); ui::TextDim("%s", note); }
            };
            for (const worldcard::Row &r : worldcard::Rows(cbody)) row(r.label, r.value, worldcard::Name(r.source));
            if (const worldcard::Hover h = worldcard::HoverMargin(g_focusobj, cbody); h.ok)
                row(std::string("Hover margin, ") + g_focusobj->Name(), worldcard::Text(h), "", h.margin < 0.0);
            ImGui::EndTable();
        }
        ImGui::EndAnimatedCollapsingHeader();
    }
    if(ImGui::BeginAnimatedCollapsingHeader("Physical parameters", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::BeginTable("table celbody designation", 2, flags))
        {
            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Mass");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%s kg", SciStr (cbody->Mass(), 4));

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Mean radius");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%s m", SciStr (cbody->Size(), 4));

            int nj;
            char cbuf[128];
            if ((nj = cbody->nJcoeff())) {
                cbuf[0] = '\0';
                for (int i = 0; i < nj; i++) {
                    sprintf (cbuf + strlen(cbuf), "J%d=%s", i+2, SciStr (cbody->Jcoeff (i),3));
                    if (i < nj-1) strcat (cbuf, ", ");
                }
            } else strcpy (cbuf, "N/A");
            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Gravitational moments");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(cbuf);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Sidereal day");
                ImGui::TableSetColumnIndex(1);
                if (cbody->RotT() < 1e90) ImGui::Text("%s s", SciStr (cbody->RotT(), 4));
                else ImGui::TextUnformatted("N/A"); // (does not rotate)

            if (el) sprintf (cbuf, "%s s", SciStr (el->OrbitT(), 4));
            else    strcpy (cbuf, "N/A");

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Orbital period");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(cbuf);

            if (planet) sprintf (cbuf, "%0.2f°", planet->Obliquity()*DEG);
            else strcpy (cbuf, "N/A");

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Obliquity");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(cbuf);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Atmosphere");
                ImGui::TableSetColumnIndex(1);
                if(planet && planet->AtmParams()) {
                    ImGui::TextUnformatted("Yes");
                } else {
                    ImGui::TextUnformatted("No");
                }


            ImGui::EndTable();
        }
        ImGui::EndAnimatedCollapsingHeader();
    }
    if(planet && planet->AtmParams() && ImGui::BeginAnimatedCollapsingHeader("Atmosphere", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::BeginTable("table celbody Atmosphere", 2, flags))
        {
            char cbuf[128];
            const ATMCONST *ap = planet->AtmParams();
            strcpy (cbuf, "Generic");
            if (cb && cb->Version() >= 2) {
                CELBODY2 *cb2 = (CELBODY2*)cb;
                ATMOSPHERE *atm = cb2->GetAtmosphere();
                if (atm) strcpy (cbuf, atm->clbkName());
            }

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Atmosphere model");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(cbuf);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Surface pressure");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(Si (FloatStr (ap->p0), "Pa").c_str());

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Surface density");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%s kg/m³", SciStr (ap->rho0));

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Specific gas constant");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%0.2f J/(K kg)", ap->R);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Specific heat ratio");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%0.2f", ap->gamma);

            ImGui::EndTable();
        }
        ImGui::EndAnimatedCollapsingHeader();
    }

    if(el && ImGui::BeginAnimatedCollapsingHeader("Osculating elements (ecliptic frame)", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::BeginTable("table celbody Osculating elements (ecliptic frame)", 2, flags))
        {
            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Semi-major axis (a)");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%s m", SciStr (el->a, 5));

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Eccentricity (e)");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%0.5g", el->e);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Inclination (i)");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%0.2f°", el->i*DEG);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Longitude of ascending node");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%0.2f°", el->theta*DEG);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Longitude of periapsis");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%0.2f°", el->omegab*DEG);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Mean longitude");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%0.2f°", el->MeanLng()*DEG);

            ImGui::EndTable();
        }
        ImGui::EndAnimatedCollapsingHeader();
    }
    if(strcmp(cbody->Name(), "Earth") && ImGui::BeginAnimatedCollapsingHeader("Geocentric celestial position", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::BeginTable("table celbody Geocentric Celestial Position", 2, flags))
        {
            char cbuf[128];
            Planet *earth = g_psys->GetPlanet ("Earth");
			Vector p (cbody->GPos() - earth->GPos());
			double r   = p.length();
			double lng = atan2 (p.z, p.x);
			double lat = p.y/r;
			double ra, dc, rah, ram, ras, dcd, dcm, dcs;
			static double ob = earth->Obliquity();
			static double cosob = cos(ob), sinob = sin(ob);
			Ecl2Equ (cosob, sinob, lng, lat, ra, dc);
			ram = modf (posangle(ra) * 24.0/Pi2, &rah) * 60.0;
			ras = modf (ram, &ram) * 60.0;
			dcm = fabs (modf (dc*DEG, &dcd)) * 60.0;
			dcs = modf (dcm, &dcm) * 60.0;

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Right ascension (RA)");
                ImGui::TableSetColumnIndex(1);
    			sprintf (cbuf, "%02.0fh %02.0fm %02.2fs", rah, ram, ras);
                ImGui::TextUnformatted(cbuf);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Declination (Dec)");
                ImGui::TableSetColumnIndex(1);
    			sprintf (cbuf, "%+02.0f° %02.0f' %02.2f''", dcd, dcm, dcs);
                ImGui::TextUnformatted(cbuf);

            ImGui::EndTable();
        }
        ImGui::EndAnimatedCollapsingHeader();
    }

    if(el && ImGui::BeginAnimatedCollapsingHeader("Ecliptic position from primary", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::BeginTable("table celbody Ecliptic position from primary", 2, flags))
        {
			Vector p (cbody->GPos() - cbody->ElRef()->GPos());
			double r   = p.length();
			double lng = atan2 (p.z, p.x);
			double lat = p.y/r;

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Longitude");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%0.3f°", DEG*posangle(lng));

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Latitude");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%0.3f°", DEG*lat);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Radial distance");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%s m", SciStr (r));

            ImGui::EndTable();
        }
        ImGui::EndAnimatedCollapsingHeader();
    }
    if(ImGui::BeginAnimatedCollapsingHeader("State propagation", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::BeginTable("table celbody State propagation", 2, flags))
        {
            if (cbody->canDynamicPosVel()) {
                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Mode");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted("Numerical");

                const GFieldData &gfd = cbody->GetGFieldData();
                if (gfd.ngrav) {
                    char cbuf[128];
                    cbuf[0] = '\0';
                    for (int i = 0; i < gfd.ngrav; i++) {
                        strcat (cbuf, g_psys->GetGravObj(gfd.gravidx[i])->Name());
                        if (i < gfd.ngrav-1) strcat (cbuf, ", ");
                    }
                    ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted("Gravity sources");
                        ImGui::TableSetColumnIndex(1);
                        ImGui::TextUnformatted(cbuf);

                }
            } else {
                ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted("Mode");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("Analytic (%s)", cb ? "module" : "2-body");
            }

            ImGui::EndTable();
        }
        ImGui::EndAnimatedCollapsingHeader();
    }
}
void DlgInfo::DrawInfoBase(Base *base) {
    ImGuiTableFlags flags = ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
    if(ImGui::BeginAnimatedCollapsingHeader("Designation", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::BeginTable("table base designation", 2, flags))
        {
            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Name");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(base->Name());

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Located on");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(base->RefPlanet()->Name());

           	double lng, lat;
        	base->EquPos (lng, lat);

            ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Position");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%07.3f° %c  %06.3f° %c",fabs(lng)*DEG, lng >= 0.0 ? 'E':'W',fabs(lat)*DEG, lat >= 0.0 ? 'N':'S');

            ImGui::EndTable();
        }
        ImGui::EndAnimatedCollapsingHeader();
    }

    // Landing pads
    //     pad 1
    //     pad xxx
    if(base->nPad()) {
        if(ImGui::BeginAnimatedCollapsingHeader("Landing pads", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::BeginTable("table Landing Pads", 2, flags))
            {
                const char *c, *statusstr[3] = {"Free", "", "Reserved"};
                for(int i=0;i<base->nPad();i++) {
                    char cbuf[256];
                    cbuf[0] = '\0';
                    int status = base->PadStatus(i)->status;
                    if (status == 1) c = base->PadStatus(i)->vessel->Name();
                    else c = statusstr[status];
                    if (base->PadStatus(i)->nav)
                        sprintf (cbuf, "ILS %06.2f ", base->PadStatus(i)->nav->GetFreq());
                    sprintf (cbuf+strlen (cbuf), "%s", c);

                    ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::Text("Pad %d", i+1);
                        ImGui::TableSetColumnIndex(1);
                        ImGui::TextUnformatted(cbuf);
                }
                ImGui::EndTable();
            }
            ImGui::EndAnimatedCollapsingHeader();
        }
    }

    // Runways
    if(base->nRwy()) {
        if(ImGui::BeginAnimatedCollapsingHeader("Runways", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::BeginTable("table Runways", 2, flags))
            {
                for(int i=0;i<base->nRwy();i++) {
                    char cbuf[256];
                    const RwySpec *rwy = base->RwyStatus (i);
                    int dir = (int)(posangle(rwy->appr1)*DEG*0.1+0.5);
                    char ils1[20], ils2[20];
                    if (rwy->ils1) sprintf (ils1, "%06.2f", rwy->ils1->GetFreq());
                    else strcpy (ils1, "--");
                    if (rwy->ils2) sprintf (ils2, "%06.2f", rwy->ils2->GetFreq());
                    else strcpy (ils2, "--");
                    sprintf (cbuf, "ILS %s/%s, length %0.0f m", ils1, ils2, rwy->length);

                    ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::Text("Runway %02d/%02d", dir, (dir+18)%36);
                        ImGui::TableSetColumnIndex(1);
                        ImGui::TextUnformatted(cbuf);
                }
                ImGui::EndTable();
            }
            ImGui::EndAnimatedCollapsingHeader();
        }
    }

    // VOR
    if(base->nVOR()) {
        if(ImGui::BeginAnimatedCollapsingHeader("VOR transmitters", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::BeginTable("table VOR", 2, flags))
            {
                for(int i=0;i<base->nVOR();i++) {
                    const Nav *nav = base->VOR(i);
                    if(nav->Type() == TRANSMITTER_VOR) {
                        ImGui::TableNextRow();
                            ImGui::TableSetColumnIndex(0);
                            ImGui::TextUnformatted(nav->GetId());
                            ImGui::TableSetColumnIndex(1);
                            ImGui::Text("%06.2f MHz, range %s", nav->GetFreq(), Si (DistStr (nav->GetRange()), "m").c_str());
                    }
                }
                ImGui::EndTable();
            }
            ImGui::EndAnimatedCollapsingHeader();
        }
    }
}

void DlgInfo::OnDraw() {
        ImGuiWindowFlags window_flags = ImGuiChildFlags_ResizeX;
        // (wide enough for both buttons at any interface size)
        const ImGuiStyle &style = ImGui::GetStyle();
        const float buttons = ImGui::CalcTextSize("Current ship").x + ImGui::CalcTextSize("Camera target").x + 4*style.FramePadding.x + style.ItemSpacing.x;
        const float avail = ImGui::GetContentRegionAvail().x, wide = std::max(ui::Px(250), buttons + 2*style.WindowPadding.x + style.ScrollbarSize);
        ImGui::BeginChild("ChildL", ImVec2(std::min(wide, 0.6f*avail), 0), true, window_flags); // (a narrow window keeps room for the data)
        {
            ImGui::BeginDisabled(!g_focusobj);
            if (ImGui::Button("Current ship")) SetBody(g_focusobj);
            ImGui::EndDisabled();
            if (wide <= 0.6f*avail) ImGui::SameLine();
            const Body *target = g_camera->Target();
            ImGui::BeginDisabled(!target || target->Type() == OBJTP_DEBRIS); // (nothing is known of a piece)
            if (ImGui::Button("Camera target")) SetBody(target);
            ImGui::EndDisabled();
            DrawTree();
        }
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("ChildR", ImVec2(0, 0), 0);
            ImVec2 button_sz(ImVec2(ImGui::GetContentRegionAvail().x, 20));
            const CelestialBody *shown = m_Kind != CBODY ? nullptr : g_psys->GetGravObj(m_SelectedTarget.c_str(), true);
            ImGui::TextUnformatted(shown ? reltravel::Controller::DisplayName(shown).c_str() : m_SelectedTarget.c_str());

            DrawInfo();

        ImGui::EndChild();
}

void DlgInfo::SetBody(const Body *body) {
	m_SelectedTarget = body->Name();
	// (a ship may have a planet's or a base's name)
	m_Kind = body->Type() == OBJTP_VESSEL ? SHIP : body->Type() == OBJTP_SURFBASE ? BASE : CBODY;
}
