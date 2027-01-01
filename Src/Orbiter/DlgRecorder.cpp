// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// ======================================================================
// Flight recorder dialog
// ======================================================================

#include "DlgRecorder.h"
#include "Orbiter.h"
#include "OrbiterAPI.h"
#include "imgui.h"
#include "imgui_extras.h"
#include "IconsFontAwesome6.h"

extern Vessel *g_focusobj;
extern Orbiter *g_pOrbiter;

DlgRecorder::DlgRecorder() : ImGuiDialog(ICON_FA_FILM " Flight recorder", {329,354}) {
	SetHelp("html/orbiter.chm", "/recorder.htm");
    strcpy(m_ScenarioFile, "test_record");
}

void DlgRecorder::OnDraw() {
    int status = g_pOrbiter->RecorderStatus();
    static const char *statestr[3] = {"Status: Idle", "Status: Recording", "Status: Playing"};
    ImGui::TextUnformatted(statestr[status]);

    switch(status) {
        case 0: DrawNormalRecording(false); break;
        case 1: DrawNormalRecording(true); break;
        case 2: DrawPlaying(); break;
    }
}

void DlgRecorder::DrawNormalRecording(bool recording) {
    if(recording) {
        if(ImGui::Button("Stop")) {
            g_pOrbiter->ToggleRecorder ();
        }
    } else {
        if(ImGui::Button("Record")) {
            if(!g_pOrbiter->ToggleRecorder ())
                ImGui::OpenPopup("Overwrite recording?");
        }
    }

    bool unused_open = true;
    if (ImGui::BeginPopupModal("Overwrite recording?", &unused_open))
    {
        ImGui::TextUnformatted("A recording with this name already exists");
        if(ImGui::Button("Overwrite")) {
            g_pOrbiter->ToggleRecorder (true);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if(ImGui::Button("Cancel")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    ImGui::Separator();
    ImGui::InputText("Name", m_ScenarioFile, sizeof(m_ScenarioFile));
    if(ImGui::BeginAnimatedCollapsingHeader("Advanced")) {
        ImGui::Checkbox("Record time warp", &g_pOrbiter->Cfg()->CfgRecPlayPrm.bRecordWarp);
        ImGui::Checkbox("Record ship switches", &g_pOrbiter->Cfg()->CfgRecPlayPrm.bRecordFocus);
        ImGui::BeginDisabled(recording);
        ImGui::Checkbox("Sample in real time", &g_pOrbiter->Cfg()->CfgRecPlayPrm.bSysInterval);
        //char buf[20]="";
        //ImGui::InputText("sec. sampling", buf, 20);
        ImGui::Separator();
        ImGui::TextUnformatted("Attitude data");
        ImGui::RadioButton("Ecliptic frame###ef1", &g_pOrbiter->Cfg()->CfgRecPlayPrm.RecordAttFrame, 0);
        ImGui::RadioButton("Local horizon frame", &g_pOrbiter->Cfg()->CfgRecPlayPrm.RecordAttFrame, 1);

        ImGui::Separator();
        ImGui::TextUnformatted("Position and velocity data");
        ImGui::RadioButton("Ecliptic frame###ef2", &g_pOrbiter->Cfg()->CfgRecPlayPrm.RecordPosFrame, 0);
        ImGui::RadioButton("Equatorial frame", &g_pOrbiter->Cfg()->CfgRecPlayPrm.RecordPosFrame, 1);
        ImGui::EndDisabled();
        ImGui::EndAnimatedCollapsingHeader();
    }
}

void DlgRecorder::DrawPlaying() {
    if(ImGui::Button("Stop")) {
        g_pOrbiter->EndPlayback ();
    }
    ImGui::Separator();
    ImGui::TextUnformatted("Playback options");
    ImGui::Checkbox("Show notes", &g_pOrbiter->Cfg()->CfgRecPlayPrm.bShowNotes);
    if(ImGui::Checkbox("Use recorded time warp", &g_pOrbiter->Cfg()->CfgRecPlayPrm.bReplayWarp)) {
		if (g_pOrbiter->Cfg()->CfgRecPlayPrm.bReplayWarp) {
			extern double RecordingSpeed;
			g_pOrbiter->SetWarpFactor (RecordingSpeed, true);
		}
    }
    if(ImGui::Checkbox("Use recorded camera", &g_pOrbiter->Cfg()->CfgRecPlayPrm.bReplayCam)) {
		if (g_pOrbiter->Cfg()->CfgRecPlayPrm.bReplayCam) {
			// should set camera according to current playback status here!
		}
    }
    if(ImGui::Checkbox("Use recorded ship switches", &g_pOrbiter->Cfg()->CfgRecPlayPrm.bReplayFocus)) {
		if (g_pOrbiter->Cfg()->CfgRecPlayPrm.bReplayFocus) {
			extern Vessel *vfocus;
			if (vfocus && vfocus != g_focusobj) g_pOrbiter->SetFocusObject (vfocus);
			// do we need to check if vfocus is valid?
		}
    }
    if(ImGui::Button("Editor")) {
        g_pOrbiter->FRecorder_ToggleEditor();        
    }
}

void DlgRecorder::GetRecordName (char *str, int maxlen) const
{
	strncpy(str, m_ScenarioFile, maxlen);
}
