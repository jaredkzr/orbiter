// Copyright (c) Martin Schweiger
// Licensed under the MIT License
#define IMGUI_DEFINE_MATH_OPERATORS
#include <algorithm>
#include <functional>
#include <list>
#include <cmath>
#include <vector>
#include <cstdarg>
#include <chrono>
#include <string>
#include "OrbiterAPI.h"
#include "imgui.h"
#include "imgui_internal.h"

#include "MenuInfoBar.h"
#include "UiTheme.h"
#include "IconsLucide.h"
#include "Camera.h"
#include "Dialogs.h"
#include "Log.h"
#include "Pane.h" // [panels]
#include "Panel2D.h" // [panels]
#include "VCockpit.h"
#include "Vessel.h"
#include "WarpFlight.h"

// =======================================================================
// Externs

extern Orbiter *g_pOrbiter;
extern Vessel *g_focusobj;
extern Camera *g_camera;
extern Pane *g_pane; // [panels]

// [panels] A 2D panel attached to the top of the screen is shown (an
// overhead panel): the menu bar and the info bars hide themselves over it,
// as the menu bar does over the HUD, until the pointer reaches them
static bool OverTopPanel ()
{
	if (!g_camera || g_camera->IsExternal() || oapiCockpitMode() != COCKPIT_PANELS || !g_pane) return false;
	Panel2D *p = g_pane->GetPanel2D();
	return p && p->AttachedTop() && p->ScreenTop() < 120.0;
}

// The same for a virtual cockpit whose controls stand at the top of the view.
// The pointer has to reach the very edge there: it works those controls
static bool OverTopControls (bool corners = false)
{
	if (!g_camera || g_camera->IsExternal() || oapiCockpitMode() != COCKPIT_VIRTUAL || !g_pane) return false;
	const VirtualCockpit *vc = g_pane->GetVC();
	return vc && vc->ControlAtTop (ui::Px(150), corners);
}

namespace {
	float g_menuBottom = 0.0f;  // the menu bar's lower edge this frame (screen; 0: none)
	float g_labelBottom = 0.0f; // the camera mode label's lower edge this frame (0: none)
	float g_cueBottom = 0.0f;   // the burn cue's (0: none)
	std::vector<ImVec4> g_noteBoxes; // the annotation panels (x0, y0, x1, y1)

	// a warp trip's strip, as the ship draws it (DgvHint::Trip): its upper and lower edge
	bool TripStrip (float &top, float &bottom)
	{
		const warpflight::Drive *d = g_focusobj ? g_focusobj->WarpIf () : nullptr;
		if (!d || d->Now () == warpflight::IDLE) return false;
		const float u = ImGui::GetMainViewport ()->Size.y / 1080.0f;
		top = 92.0f * u, bottom = 154.0f * u;
		return true;
	}
}
extern TimeData td;

const ImGuiWindowFlags INFOFLAGS = ImGuiWindowFlags_NoTitleBar |
	ImGuiWindowFlags_NoInputs |
	ImGuiWindowFlags_NoNav |
	ImGuiWindowFlags_NoScrollbar |
	ImGuiWindowFlags_AlwaysAutoResize |
	ImGuiWindowFlags_NoCollapse |
	ImGuiWindowFlags_NoMove |
	ImGuiWindowFlags_NoSavedSettings |
	ImGuiWindowFlags_NoFocusOnAppearing |
	ImGuiWindowFlags_NoBringToFrontOnFocus |
	ImGuiWindowFlags_NoDocking;

template<std::size_t N>
struct MovingAverage {
    float buf[N]{};
    std::size_t idx = 0;
    std::size_t count = 0;
    float sum = 0.0;

    float add(float x) {
        sum -= buf[idx];
        buf[idx] = x;
        sum += x;

        idx = (idx + 1) % N;
        if (count < N) ++count;

        return sum / count;
    }
};

// the icons of Orbiter's own menu commands (Orbiter.cpp, RegisterMenuCmd)
static const char *BuiltinGlyph(const char *label)
{
	static const struct { const char *label, *glyph; } g[] = {
		{"Ship", ICON_LC_ROCKET}, {"Camera", ICON_LC_CAMERA}, {"Time", ICON_LC_FAST_FORWARD},
		{"Functions", ICON_LC_SQUARE_FUNCTION}, {"Info", ICON_LC_INFO},
		{"Map", ICON_LC_MAP}, {"MFD", ICON_LC_MONITOR},
		{"Record", ICON_LC_CIRCLE_DOT},
	};
	for (auto &e : g) if (!strcmp(label, e.label)) return e.glyph;
	return nullptr;
}

// a menu button's icon: a glyph centred in bb, a light shade when hovered
static void DrawGlyph(ImDrawList *dl, const ImRect &bb, const char *glyph, bool hovered, bool held, ImVec2 offset = ImVec2(0,0))
{
	ImVec2 a = bb.Min - offset, b = bb.Max - offset;
	if (hovered || held) dl->AddRectFilled(a, b, ui::Col32(ui::TEXT, held ? 0.14f : 0.08f), ui::Px(8));
	float sz = (b.y - a.y) * 0.56f;
	ImGui::PushFont(ui::GetFonts().body, sz / ui::Scale()); // (sizes are given at 1080 lines)
	ImVec2 ts = ImGui::CalcTextSize(glyph);
	dl->AddText(ImVec2((a.x + b.x - ts.x) * 0.5f, (a.y + b.y - ts.y) * 0.5f), ui::Col32(ui::TEXT, hovered ? 1.0f : 0.85f), glyph);
	ImGui::PopFont();
}

namespace {
	// the menu bar's measures, at 1080 lines
	const float BAR_BUTTON = 35.0f, BAR_SPACING = 18.0f, BAR_LABEL = 18.0f;
	const float BAR_SPEED = 10.0f; // how fast the bars come and go [1/s]
}

// The menu bar: the tools used while flying. What concerns the game itself
// (save, settings, keys, leave) is in the flight menu (Esc, DlgFlightMenu)
class DynamicMenuBar: public ImGuiDialog
{
	struct MenuItem {
		std::string label;
		SURFHANDLE texture;
		CustomFunc func;
		void *context;
		ImTextureID texId;
		const char *glyph;   // the icon of a built-in command (else the texture's)
		int id;
		MenuItem(const char *label_, const char *path, int id_, CustomFunc func_, void *context_):label(label_),func(func_),context(context_),id(id_) {
			glyph = BuiltinGlyph(label_);
			texture = glyph ? NULL : oapiLoadTexture(path);
			if(!texture && !glyph) oapiAddNotification(OAPINOTIF_ERROR, "Cannot find menu item texture", path);
			texId = texture ? ImGui::GetImTextureID(texture) : ImTextureID();
		}
		~MenuItem() {
			if(texture)
				oapiDestroySurface(texture);
		}
		MenuItem(const MenuItem&) = delete; // (it owns the texture)
		MenuItem& operator=(const MenuItem&) = delete;
	};

	const ImGuiWindowFlags MENUFLAGS = ImGuiWindowFlags_NoTitleBar |
		ImGuiWindowFlags_NoScrollbar |
		ImGuiWindowFlags_AlwaysAutoResize |
		ImGuiWindowFlags_NoCollapse |
		ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoBackground |
		ImGuiWindowFlags_NoFocusOnAppearing |
		ImGuiWindowFlags_DockNodeHost |
		ImGuiWindowFlags_NoBringToFrontOnFocus |
		ImGuiWindowFlags_NoDocking |
		ImGuiWindowFlags_NoNav;

	CFG_UIPRM &prm;
	std::list<MenuItem> items; // Orbiter's own, then the plugins'
	float shown = 0.0f;        // auto-hide: 0 retracted, 1 in view

	/// The menu bar's mode: as configured, but a menu bar always shown
	/// hides itself (until the pointer reaches it) over the head-up display
	/// of the 2D cockpit, whose heading tape it would cover
	int MenuMode() const {
		if (prm.MenuMode == 0 && !g_camera->IsExternal() && oapiCockpitMode() != COCKPIT_VIRTUAL && oapiGetHUDMode() != HUD_NONE)
			return 2;
		if (prm.MenuMode == 0 && (OverTopPanel() || OverTopControls())) return 2; // [panels]
		return prm.MenuMode;
	}

	/// A button with its label below; true when clicked
	bool Button(const MenuItem &item) {
		ImGuiWindow *window = ImGui::GetCurrentWindow();
		const char *label = item.label.c_str();
		const float size = std::round(BAR_BUTTON * ui::Scale());
		ImRect bb(window->DC.CursorPos, window->DC.CursorPos + ImVec2(size, size));
		bool ret;
		if (item.glyph) {
			ret = ImGui::InvisibleButton(label, ImVec2(size, size));
			DrawGlyph(window->DrawList, bb, item.glyph, ImGui::IsItemHovered(), ImGui::IsItemActive());
		} else
			ret = ImGui::ImageButton(label, item.texId, ImVec2(size, size));
		ui::PushFont(ui::GetFonts().medium, ui::SIZE_SMALL);
		float w = ImGui::CalcTextSize(label, NULL, true).x;
		window->DrawList->AddText(ImVec2((bb.Min.x + bb.Max.x - w) * 0.5f, bb.Max.y + ui::Px(1)),
			ui::Col32(ImGui::IsItemHovered() ? ui::TEXT : ui::TEXT_DIM), label);
		ui::PopFont();
		return ret;
	}

public:
	DynamicMenuBar(): ImGuiDialog("DynamicMenu"), prm(g_pOrbiter->Cfg()->CfgUIPrm) {
		for(auto &item: g_pOrbiter->menuitems)
			AddMenuItem(item.label.c_str(), item.imagepath.c_str(), item.id, item.func, item.context);
	}
	void OnDraw() {}

	void AddMenuItem(const char *label, const char *imagepath, int id, CustomFunc func, void *context = NULL) {
		items.emplace_back(label, imagepath, id, func, context);
	}
	void DelMenuItem(int id) {
		items.remove_if([id](const MenuItem &item) { return item.id == id; });
	}

	void Display() {
		g_menuBottom = 0.0f;
		const int mode = MenuMode();
		if(mode == 1) return; // hidden

		ImGuiViewport *viewport = ImGui::GetMainViewport();
		// Force viewport, we don't want the menu bar to pop out
		// of the main window when we scroll it outside of view
		ImGui::SetNextWindowViewport(viewport->ID);
		const ImVec2 pad = ImGui::GetStyle().WindowPadding;
		const float height = pad.y * 2.0f + BAR_BUTTON * ui::Scale() + ui::Px(BAR_LABEL);
		// auto-hide: the bar retracted out of view (the window's padding
		// below it, still on screen, brings it back on hover)
		const float y = mode == 2 ? -(height + 2.0f) * (1.0f - shown) : 0.0f;
		ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + viewport->Size.x / 2.0f, viewport->Pos.y + y), ImGuiCond_Always, ImVec2(0.5, 0));

		CustomFunc func = nullptr;
		void *context = nullptr;
		if(ImGui::Begin("##MenuInfoBar", nullptr, MENUFLAGS)) {
			// the bar: a panel behind the buttons and their labels
			ImGuiWindow *w = ImGui::GetCurrentWindow();
			ImVec2 b0 = w->Pos, b1 (w->Pos.x + w->Size.x, w->Pos.y + std::min (w->Size.y, height));
			w->DrawList->AddRectFilled(b0, b1, ui::Col32(ui::WINDOW), ui::Px(12)); // (opaque: the blend is linear, the HUD would show)
			w->DrawList->AddRect(b0, b1, ui::Col32(ui::LINE, 0.7f), ui::Px(12), 0, std::max (1.0f, ui::Scale()));
			g_menuBottom = b1.y;

			// Expand the bounding box a bit above the window so that the menubar
			// doesn't disappear when the user overshoots with the mouse cursor
			ImVec2 bbmin = ImGui::GetCursorScreenPos() - pad;
			ImVec2 bbmax = bbmin + ImGui::GetContentRegionAvail() + pad * 2.0f;
			bbmin.y -= 100;
			const float step = BAR_SPEED * ImGui::GetIO().DeltaTime;
			if(ImGui::IsMouseHoveringRect(bbmin, bbmax, false))
				shown = std::min(1.0f, shown + step);
			else {
				// Release focus so we can use the keyboard without having to click
				// on the screen after interacting with the menu bar
				if(ImGui::IsWindowFocused())
					ImGui::SetWindowFocus(NULL);
				shown = std::max(0.0f, shown - step);
			}

			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, ui::Col(ui::TEXT, 0.14f));
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ui::Col(ui::TEXT, 0.08f));
			ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0,0));
			ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0,0));
			bool first = true;
			for(const MenuItem &item: items) {
				if(item.label == "Functions" && !g_pOrbiter->ncustomcmd) continue; // (no plugin has added one)
				if(!first) ImGui::SameLine(0.0f, BAR_SPACING * ui::Scale());
				first = false;
				if(Button(item)) func = item.func, context = item.context;
			}
			// the labels' room; below it, when it hides itself, a strip that
			// stays on screen to bring it back on hover
			ImGui::Dummy(ImVec2(0, ui::Px(BAR_LABEL) + (mode == 2 ? ui::Px(20) : 0.0f)));
			ImGui::PopStyleVar(2);
			ImGui::PopStyleColor(3);
		}
		ImGui::End();
		if(func) func(context); // (after the bar: it may add or remove buttons)
	}
};


// The frame rate (Settings > Display: in the top-left or top-right info
// box): frames per second and the frame time, the 1% low (the frame rate of
// the slowest frames: stutter), and a graph of the recent frame times
void InfoRow(const char *label, const char *fmt, ...);

class InfoFrameRate {
	static const int N = 240;          // frame times kept
	float dt[N] = {};                  // [s]
	int head = 0, count = 0;
	double shownT = -1.0;              // (the numbers are updated a few times a second, to be readable)
	float fps = 0.0f, ms = 0.0f, low = 0.0f;
	uint64_t lastFrame = ~0ull;
public:
	void Update() {
		if (td.UiT0 < 0.0) return;
		ImGuiContext &g = *GImGui;
		if ((uint64_t)g.FrameCount == lastFrame) return; // (once per frame, wherever it is shown)
		lastFrame = (uint64_t)g.FrameCount;
		float d = (float)td.UiDT ();
		if (d <= 0.0f || d > 5.0f) return;
		dt[head] = d;
		head = (head + 1) % N;
		count = std::min(count + 1, N);
		if (td.UiT1 - shownT >= 0.25 || shownT < 0.0) {
			shownT = td.UiT1;
			// the mean of the last half second
			float sum = 0.0f; int n = 0;
			for (int k = 1; k <= count && sum < 0.5f; k++) sum += dt[(head - k + N) % N], n++;
			ms = n ? 1e3f * sum / n : 0.0f;
			fps = sum > 0.0f ? n / sum : 0.0f;
			// the 1% low: the frame rate of the slowest 1% of the frames kept
			std::vector<float> v(dt, dt + N);
			v.resize(count);
			size_t k = std::max<size_t>(1, count / 100);
			std::nth_element(v.begin(), v.begin() + (k - 1), v.end(), std::greater<float>());
			float slow = 0.0f;
			for (size_t i = 0; i < k; i++) slow += v[i];
			low = slow > 0.0f ? k / slow : 0.0f;
		}
	}
	void Display() {
		Update();
		const ui::Fonts &f = ui::GetFonts();
		ui::PushFont(f.mono, ui::SIZE_SMALL + 0.5f);
		InfoRow("FPS", "%.0f  \xC2\xB7  %.1f ms", fps, ms);
		InfoRow("1% ", "%.0f low", low);
		ui::PopFont();
		ImGui::Dummy(ImVec2(0, ui::Px(3)));
		// the frame times: a line over the last frames (the scale: 33 ms or
		// the slowest frame; a reference at 60 per second)
		ImVec2 p = ImGui::GetCursorScreenPos();
		float w = std::max(ui::Px(150), ImGui::GetContentRegionAvail().x), h = ui::Px(26);
		ImGui::Dummy(ImVec2(w, h));
		if (count < 2) return;
		ImDrawList *dl = ImGui::GetWindowDrawList();
		float a = ImGui::GetStyle().Alpha;
		dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), ui::Col32(ui::RAISED, 0.5f * a), ui::Px(3));
		float top = 1.0f / 30.0f;
		for (int k = 0; k < count; k++) top = std::max(top, dt[k]);
		float y60 = p.y + h - h * (1.0f / 60.0f) / top;
		dl->AddLine(ImVec2(p.x, y60), ImVec2(p.x + w, y60), ui::Col32(ui::TEXT_DIM, 0.35f * a), 1.0f);
		ImVec2 pts[N];
		int n = 0;
		for (int k = count; k >= 1; k--) {
			float d = dt[(head - k + N) % N];
			pts[n++] = ImVec2(p.x + w * (float)(count - k) / (N - 1), p.y + h - h * std::min(d / top, 1.0f));
		}
		dl->PushClipRect(p, ImVec2(p.x + w, p.y + h), true);
		dl->AddPolyline(pts, n, ui::Col32(ui::ACCENT, a), ImDrawFlags_None, std::max(1.0f, ui::Scale()));
		dl->PopClipRect();
	}
};

const float OPACITY_NONE = 0.001f;
void AnimateOpacity(float &animStateOpacity)
{
	CFG_UIPRM &prm = g_pOrbiter->Cfg()->CfgUIPrm;
	const bool controls = OverTopControls(true); // (the info boxes stand in the corners)
	if(prm.InfoMode == 0 && !OverTopPanel() && !controls) { // show ([panels] auto-hide over an overhead panel)
		animStateOpacity = 1.0f;
		return;
	}
	ImGuiIO& io = ImGui::GetIO();
	bool show = io.MousePos.y < (ImGui::GetCursorScreenPos().y + ImGui::GetContentRegionAvail().y);
	if(controls) show = io.MousePos.y >= 0.0f && io.MousePos.y < ui::Px(8);
	if(show) {
		if(animStateOpacity < 1.0f) {
			animStateOpacity += BAR_SPEED * io.DeltaTime / 3.0f;
			if(animStateOpacity > 1.0f) animStateOpacity = 1.0f;
		}
	} else {
		if(animStateOpacity > OPACITY_NONE) {
			animStateOpacity -= BAR_SPEED * io.DeltaTime / 3.0f;
			// Don't set it to 0 or ImGui will optimize the drawing away and return false on Begin
			if(animStateOpacity < OPACITY_NONE) animStateOpacity = OPACITY_NONE;
		}
	}
}

// the info bars' look: a small panel, labels dimmed beside the values
void InfoBegin(float opacity, const CFG_UIPRM &prm)
{
	ImGui::PushStyleVar(ImGuiStyleVar_Alpha, opacity);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ui::Px(14), ui::Px(10)));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, ui::Px(8));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ui::Px(6), ui::Px(2)));
	ImGui::PushStyleColor(ImGuiCol_Border, ui::Col(ui::LINE, 0.6f));
	ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.f, 0.f, 0.f, 0.f));
	// (InfobarOpacity 0-10; the blending is linear: scaled down so that 2,
	// the default, is a light shade)
	ImGui::SetNextWindowBgAlpha(std::min(1.0f, 0.25f + prm.InfoOpacity/10.0f * 0.7f) * opacity);
}

void InfoEnd()
{
	ImGui::PopStyleColor(2);
	ImGui::PopStyleVar(4);
}

void InfoRow(const char *label, const char *fmt, ...)
{
	ImGui::PushStyleColor(ImGuiCol_Text, ui::Col(ui::TEXT_DIM));
	ImGui::TextUnformatted(label);
	ImGui::PopStyleColor();
	ImGui::SameLine(0, ui::Px(8));
	va_list args;
	va_start(args, fmt);
	ImGui::TextV(fmt, args);
	va_end(args);
}

// the two keys everything else is found with
void KeyLabels()
{
	auto key = [](const char *k, const char *what) {
		ui::KeyCap(k);
		ImGui::SameLine(0, ui::Px(6));
		ui::PushFont(ui::GetFonts().mono, ui::SIZE_SMALL);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ui::Px(2)); // (KeyCap's edge: on one line with its text)
		ImGui::PushStyleColor(ImGuiCol_Text, ui::Col(ui::TEXT, 0.8f));
		ImGui::TextUnformatted(what);
		ImGui::PopStyleColor();
		ui::PopFont();
	};
	const std::string k = g_pOrbiter->Controls().Key("overlay");
	if (!k.empty()) key(k.c_str(), "Keys"), ImGui::SameLine(0, ui::Px(14));
	key("Esc", "Menu");
}

class InfoTime: public ImGuiDialog {
	InfoFrameRate *fps;
	float animStateOpacity;
public:
	InfoTime(InfoFrameRate *fps_):ImGuiDialog("InfoTime"),fps(fps_),animStateOpacity(OPACITY_NONE) {}
	void OnDraw() {}

	void Display() {
		CFG_UIPRM &prm = g_pOrbiter->Cfg()->CfgUIPrm;
		if(prm.InfoMode == 1)
			return;
		ImGuiViewport *viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowViewport(viewport->ID);
		float m = ui::Px(10);
		ImGui::SetNextWindowPos(viewport->Pos+ImVec2(viewport->Size.x - m, m),ImGuiCond_Always, ImVec2(1,0));

		InfoBegin(animStateOpacity, prm);
		if(ImGui::Begin("##InfoTime", nullptr, INFOFLAGS)) {
			AnimateOpacity(animStateOpacity);
			const ui::Fonts &f = ui::GetFonts();
			ui::PushFont(f.mono, ui::SIZE_SMALL + 0.5f);
			ImGui::TextUnformatted(DateStr (td.MJD1));
			if(prm.bInfoDetails) {
				InfoRow("MJD", "%0.4f", td.MJD1);
				if(td.SimT1 < 1e7) InfoRow("SIM", "%.0f s", td.SimT1);
				else InfoRow("SIM", "..%07.0f s", fmod (td.SimT1, 1e7));
			}
			ui::PopFont();

			// state: paused, time acceleration, recording, playback
			bool rec = g_pOrbiter->RecorderStatus() == 1, play = g_pOrbiter->IsPlayback();
			bool paused = !g_pOrbiter->IsRunning();
			bool warp = td.Warp() != 1.0 || prm.bWarpAlways || g_pOrbiter->ShipWarp() > 0.0;
			if (paused || warp || rec || play) {
				ImGui::Dummy(ImVec2(0, ui::Px(2)));
				bool first = true;
				auto badge = [&](const char *t, ui::Colour c) {
					if (!first) ImGui::SameLine(0, ui::Px(6));
					first = false;
					ui::Badge(t, c);
				};
				if (paused) badge(ICON_LC_PAUSE " PAUSED", ui::CAUTION);
				else if (warp) {
					char buf[64];
					auto fmt = [](char *b, double w) {
						if (w >= 999999.5) sprintf (b, ICON_LC_FAST_FORWARD " %0.3g%s\xC3\x97", w < 999.5e6 ? w*1e-6 : w < 999.5e9 ? w*1e-9 : w*1e-12, w < 999.5e6 ? " M" : w < 999.5e9 ? " G" : " T"); // (as rounded: no exponent)
						else sprintf (b, ICON_LC_FAST_FORWARD " %0.*f\xC3\x97", w < 9.99 ? 1:0, w);
					};
					if (g_pOrbiter->ShipWarp() > 0.0) { // (ship-time warp: on the focus vessel's clock)
						fmt (buf, g_pOrbiter->ShipWarp());
						strcat (buf, " SHIP");
					} else fmt (buf, td.Warp());
					badge(buf, td.Warp() == 1.0 && g_pOrbiter->ShipWarp() <= 0.0 ? ui::TEXT_DIM : ui::CAUTION);
				}
				if (rec) badge(fmod (td.UiT1, 1.0) < 0.5 ? ICON_LC_CIRCLE_DOT " REC" : ICON_LC_CIRCLE " REC", ui::WARNING);
				if (play) badge(ICON_LC_PLAY " PLAYBACK", ui::ACCENT);
			}

			if (prm.bKeyLabels) {
				ImGui::Dummy(ImVec2(0, ui::Px(2)));
				KeyLabels();
			}

			if(prm.FPS == 2)
				fps->Display();
		}
		if(ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows))
			ImGui::SetWindowFocus(NULL);
		ImGui::End();
		InfoEnd();

		// in a cabin whose controls stand at the top the box is away: its keys alone
		const float a = prm.InfoMode == 0 && prm.bKeyLabels && OverTopControls(true) ? 1.0f - animStateOpacity : 0.0f;
		if (a <= OPACITY_NONE) return;
		ImGui::SetNextWindowViewport(viewport->ID);
		ImGui::SetNextWindowPos(viewport->Pos+ImVec2(viewport->Size.x - m, m),ImGuiCond_Always, ImVec2(1,0));
		InfoBegin(a, prm);
		ImGui::SetNextWindowBgAlpha(0.8f * a); // (switches may be behind it)
		if(ImGui::Begin("##InfoKeys", nullptr, INFOFLAGS)) KeyLabels();
		ImGui::End();
		InfoEnd();
	}
};

class InfoTarget: public ImGuiDialog {
	InfoFrameRate *fps;
	float animStateOpacity;
public:
	InfoTarget(InfoFrameRate *fps_):ImGuiDialog("InfoTarget"),fps(fps_),animStateOpacity(OPACITY_NONE) {}
	void OnDraw() {}
	void Display() {
		CFG_UIPRM &prm = g_pOrbiter->Cfg()->CfgUIPrm;
		if(prm.InfoMode == 1 || (!prm.bInfoDetails && prm.FPS != 1)) {
			animStateOpacity = OPACITY_NONE;
			return;
		}
		ImGuiViewport *viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowViewport(viewport->ID);
		float m = ui::Px(10);
		// (the glass cockpit's engine and propellant panel has the corner: beside it)
		float x0 = 0.0f;
		if (oapiCameraInternal() && oapiCockpitMode() == COCKPIT_GENERIC)
			x0 = 195.0f * std::max(0.625f, viewport->Size.y / 800.0f) + ui::Px(4);
		ImGui::SetNextWindowPos(viewport->Pos + ImVec2(m + x0, m));
		InfoBegin(animStateOpacity, prm);
		if(ImGui::Begin("##InfoTarget", nullptr, INFOFLAGS)) {
			AnimateOpacity(animStateOpacity);
			const ui::Fonts &f = ui::GetFonts();
			ui::PushFont(f.mono, ui::SIZE_SMALL + 0.5f);

			if (prm.bInfoDetails) {
				InfoRow("TGT", "%s", g_camera->Target()->Name());
				if (g_camera->IsExternal()) {
					switch (g_camera->GetExtMode()) {
						default: InfoRow("CAM", "%s", Camera::ExtModeName (g_camera->GetExtMode())); break;
						case CAMERA_GROUNDOBSERVER:   InfoRow("CAM", "Ground %s", g_camera->GroundObserver_TargetLock() ? "(target lock)" : "(free)"); break;
					}
				} else {
					InfoRow("CAM", "Cockpit");
				}
				if (g_camera->IsExternal())
					InfoRow("FOV", "%0.0f\xC2\xB0  \xC2\xB7  %s", 2.0*Deg(g_camera->Aperture()), DistStr (g_camera->Distance())+1);
				else
					InfoRow("FOV", "%0.0f\xC2\xB0", 2.0*Deg(g_camera->Aperture()));
			}

			if(prm.FPS == 1)
				fps->Display();

			ui::PopFont();
		}
		if(ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows))
			ImGui::SetWindowFocus(NULL);
		ImGui::End();
		InfoEnd();
	}
};

// The outside view's modes and their keys, for a moment after a key changed them: under the menu bar
class CameraModeLabel: public ImGuiDialog {
public:
	CameraModeLabel(): ImGuiDialog("CameraModeLabel") {}
	void OnDraw() {}
	void Display() {
		const double SHOW = 2.2, FADEIN = 0.12, FADEOUT = 0.45;
		g_labelBottom = 0.0f;
		double t = g_camera->SinceModeChange();
		if (!g_camera->IsExternal() || t < 0.0 || t > SHOW) return;
		float a = (float)(t < FADEIN ? t / FADEIN : t > SHOW - FADEOUT ? (SHOW - t) / FADEOUT : 1.0);
		ImGuiViewport *viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowViewport(viewport->ID);
		float y = std::max(viewport->Pos.y + ui::Px(10), g_menuBottom + ui::Px(8)), top, bottom;
		if (TripStrip(top, bottom)) y = std::max(y, viewport->Pos.y + bottom + ui::Px(8));
		ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + viewport->Size.x * 0.5f, y), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
		CFG_UIPRM &prm = g_pOrbiter->Cfg()->CfgUIPrm;
		InfoBegin(a, prm);
		if (ImGui::Begin("##CameraMode", nullptr, INFOFLAGS | ImGuiWindowFlags_NoInputs)) {
			auto key = [](const char *function) {
				const std::string k = g_pOrbiter->Controls().Key(function);
				if (k.empty()) return;
				ui::KeyCap(k.c_str());
				ImGui::SameLine(0, ui::Px(8));
			};
			auto dim = [](const char *text) { // (on one line: ui::TextDim wraps)
				ImGui::PushStyleColor(ImGuiCol_Text, ui::Col(ui::TEXT_DIM));
				ImGui::TextUnformatted(text);
				ImGui::PopStyleColor();
			};
			const ExtCamMode now = g_camera->GetExtMode();
			std::vector<ExtCamMode> row;
			for (ExtCamMode m : Camera::Cycle()) if (g_camera->TrackModeAvailable(m)) row.push_back(m);
			if (std::find(row.begin(), row.end(), now) == row.end()) row.push_back(now); // (chosen in the camera window)
			key("view");
			dim("Cockpit");
			ImGui::SameLine(0, ui::Px(18));
			if (row.size() > 1) key("camera_next");
			const ui::Fonts &f = ui::GetFonts();
			for (size_t i = 0; i < row.size(); i++) {
				if (i) ImGui::SameLine(0, ui::Px(12));
				if (row[i] == now) {
					ui::PushFont(f.strong, ui::SIZE_BODY);
					ImGui::TextUnformatted(Camera::ExtModeName(row[i]));
					ui::PopFont();
				} else
					dim(Camera::ExtModeName(row[i]));
			}
			if (now == CAMERA_FLYBY) { // (it stands where it is once the ship has passed)
				ImGui::SameLine(0, ui::Px(18));
				key("view_reset");
				dim("Reset view");
			}
			g_labelBottom = ImGui::GetWindowPos().y + ImGui::GetWindowHeight();
		}
		ImGui::End();
		InfoEnd();
	}
};

// =======================================================================
// Flight events: banners under the menu bar

float screentop::ForCue (float width, float height)
{
	const ImGuiViewport *vp = ImGui::GetMainViewport();
	const float x = vp->Pos.x + 0.5f * vp->Size.x, gap = ui::Px(8);
	float low = std::max(g_menuBottom, g_labelBottom), top, bottom;
	// (each only if it is in the way: the next one lower down)
	auto y = [&]() { return low > 0.0f ? low + gap : vp->Pos.y + gap; };
	if (TripStrip(top, bottom) && y() + height > vp->Pos.y + top) low = std::max(low, vp->Pos.y + bottom);
	for (size_t pass = 0; pass < g_noteBoxes.size(); pass++)
		for (const ImVec4 &b : g_noteBoxes)
			if (b.z > x - 0.5f * width && b.x < x + 0.5f * width && b.w > y() && b.y < y() + height) low = b.w;
	return low;
}

void screentop::Cue (float bottom) { g_cueBottom = bottom; }

namespace {
	struct FlightEvent {
		flightevent::Level level;
		std::string title, detail, key, hint;
		double t0, duration; // [s] (steady clock)
		int count = 1;
	};
	std::vector<FlightEvent> g_events; // newest first

	double Now()
	{
		using namespace std::chrono;
		return duration<double>(steady_clock::now().time_since_epoch()).count();
	}
}

void flightevent::Post (Level level, const char *title, const char *detail, const char *key, const char *hint, double duration)
{
	static const double DURATION[4] = { 6.0, 5.0, 9.0, 10.0 }; // (a vessel lost: Esc opens the flight menu as "flight over")
	std::string t (title ? title : ""), d (detail ? detail : "");
	LOGOUT ("%s%s%s", t.c_str(), d.empty() ? "" : ": ", d.c_str());
	for (auto it = g_events.begin(); it != g_events.end(); ++it)
		if (it->title == t && it->detail == d) { // (again: counted, shown afresh)
			FlightEvent e = *it;
			e.count++;
			e.t0 = Now();
			g_events.erase(it);
			g_events.insert(g_events.begin(), e);
			return;
		}
	FlightEvent e;
	e.level = level;
	e.title = t, e.detail = d;
	e.key = key ? key : "", e.hint = hint ? hint : "";
	e.t0 = Now();
	e.duration = duration > 0.0 ? duration : DURATION[level];
	g_events.insert(g_events.begin(), e);
	const size_t MAXSHOWN = 3;
	if (g_events.size() > MAXSHOWN) g_events.resize(MAXSHOWN);
}

void flightevent::Clear ()
{
	g_events.clear();
}

class EventBanners: public ImGuiDialog {
public:
	EventBanners(): ImGuiDialog("EventBanners") {}
	void OnDraw() {}
	void Display() {
		const double FADEIN = 0.2, FADEOUT = 0.6;
		double now = Now();
		g_events.erase(std::remove_if(g_events.begin(), g_events.end(),
			[now](const FlightEvent &e) { return now - e.t0 > e.duration; }), g_events.end());
		if (g_events.empty()) return;

		static const ui::Colour colour[4] = { ui::ACCENT, ui::SUCCESS, ui::CAUTION, ui::WARNING };
		static const char *icon[4] = { ICON_LC_INFO, ICON_LC_CIRCLE_CHECK, ICON_LC_TRIANGLE_ALERT, ICON_LC_OCTAGON_ALERT };
		ImGuiViewport *viewport = ImGui::GetMainViewport();
		float y = std::max({viewport->Pos.y + ui::Px(12), g_menuBottom + ui::Px(10), g_labelBottom + ui::Px(8), g_cueBottom + ui::Px(8)}), top, bottom;
		if (TripStrip(top, bottom)) y = std::max(y, viewport->Pos.y + bottom + ui::Px(8));
		// (in the cockpit the HUD's own lines are at the top: below them)
		if (oapiCameraInternal() && oapiGetHUDMode() != HUD_NONE) y = std::max(y, viewport->Pos.y + viewport->Size.y * 0.11f);
		const ui::Fonts &f = ui::GetFonts();
		int i = 0;
		for (const FlightEvent &e : g_events) {
			double t = now - e.t0;
			float a = (float)std::clamp(std::min(t / FADEIN, (e.duration - t) / FADEOUT), 0.0, 1.0);
			ui::Colour c = colour[e.level];
			ImGui::SetNextWindowViewport(viewport->ID);
			ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + viewport->Size.x * 0.5f, y), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
			ImGui::SetNextWindowSizeConstraints(ImVec2(ui::Px(420), 0), ImVec2(ui::Px(640), FLT_MAX));
			ImGui::PushStyleVar(ImGuiStyleVar_Alpha, a);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, ui::Px(10));
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ui::Px(18), ui::Px(12)));
			ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ui::Px(8), ui::Px(4)));
			ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::Col(ui::WINDOW, 0.94f));
			ImGui::PushStyleColor(ImGuiCol_Border, ui::Col(c, 0.45f));
			char id[32];
			snprintf(id, sizeof(id), "##flightevent%d", i++);
			if (ImGui::Begin(id, nullptr, INFOFLAGS | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize)) {
				ImGuiWindow *w = ImGui::GetCurrentWindow();
				// a strip in the level's colour down the left edge
				w->DrawList->AddRectFilled(w->Pos, ImVec2(w->Pos.x + ui::Px(4), w->Pos.y + w->Size.y), ui::Col32(c, a), ui::Px(10), ImDrawFlags_RoundCornersLeft);
				ui::PushFont(f.body, ui::SIZE_BODY + 6.0f);
				ImGui::PushStyleColor(ImGuiCol_Text, ui::Col(c));
				ImGui::TextUnformatted(icon[e.level]);
				ImGui::PopStyleColor();
				ui::PopFont();
				ImGui::SameLine(0, ui::Px(14));
				ImGui::BeginGroup();
				ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ui::Px(540));
				ui::PushFont(f.strong, ui::SIZE_BODY + 2.0f);
				ImGui::TextUnformatted(e.title.c_str());
				ui::PopFont();
				if (e.count > 1) {
					ImGui::SameLine(0, ui::Px(8));
					ui::TextDim("\xC3\x97%d", e.count);
				}
				if (!e.detail.empty()) {
					ImGui::PushStyleColor(ImGuiCol_Text, ui::Col(ui::TEXT_DIM));
					ImGui::TextUnformatted(e.detail.c_str());
					ImGui::PopStyleColor();
				}
				if (!e.key.empty() || !e.hint.empty()) {
					ImGui::Dummy(ImVec2(0, ui::Px(2)));
					if (!e.key.empty()) {
						ui::KeyCap(e.key.c_str());
						ImGui::SameLine(0, ui::Px(8));
					}
					ui::TextDim("%s", e.hint.c_str());
				}
				ImGui::PopTextWrapPos();
				ImGui::EndGroup();
				y += ImGui::GetWindowHeight() + ui::Px(8);
			}
			ImGui::End();
			ImGui::PopStyleColor(2);
			ImGui::PopStyleVar(4);
		}
	}
};

// =======================================================================
// Screen annotations (oapiCreateAnnotation: scripts, tutorials, recorded
// flights' notes): panels at the annotation's place, its text wrapped to
// its box, a strip and the text in its colour

class AnnotationPanels: public ImGuiDialog {
public:
	AnnotationPanels(): ImGuiDialog("AnnotationPanels") {}
	void OnDraw() {}
	void Display() {
		int n = 0;
		g_noteBoxes.clear();
		for (DWORD i = 0; i < g_pOrbiter->nAnnotation(); i++)
			Panel(g_pOrbiter->Annotation(i), n++);
		if (g_pOrbiter->Cfg()->CfgRecPlayPrm.bShowNotes)
			Panel(g_pOrbiter->SNotePB(), n++);
	}
private:
	void Panel(const oapi::ScreenAnnotation *sn, int idx) {
		if (!sn || !*sn->Text()) return;
		int x1, y1, x2, y2;
		sn->Box(x1, y1, x2, y2);
		ImGuiViewport *viewport = ImGui::GetMainViewport();
		// (the box was laid out for the old text, a size a 35th of the
		// screen's height: the panel's text is smaller, its box narrower)
		float scale = (float)std::clamp(sn->Size(), 0.5, 2.0);
		float size = ui::SIZE_BODY * 1.15f * scale;
		float boxw = std::max(ui::Px(240), (float)(x2 - x1));
		COLORREF col = sn->Colour();
		ImVec4 c((col & 0xFF) / 255.0f, ((col >> 8) & 0xFF) / 255.0f, ((col >> 16) & 0xFF) / 255.0f, 1.0f);
		// (sRGB colours of the scripts, to the linear blend; lightened for reading on the panel)
		ImVec4 lc = ui::Srgb(((unsigned)(c.x*255) << 16) | ((unsigned)(c.y*255) << 8) | (unsigned)(c.z*255));
		ImVec4 tc(lc.x + (1.0f - lc.x) * 0.35f, lc.y + (1.0f - lc.y) * 0.35f, lc.z + (1.0f - lc.z) * 0.35f, 1.0f);
		float pad = ui::Px(16);
		ImGui::SetNextWindowViewport(viewport->ID);
		ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + x1, viewport->Pos.y + y1), ImGuiCond_Always);
		ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(boxw, FLT_MAX));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, ui::Px(10));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad + ui::Px(4), ui::Px(12)));
		ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::Col(ui::WINDOW, 0.86f));
		ImGui::PushStyleColor(ImGuiCol_Border, ui::Col(ui::LINE, 0.6f));
		char id[32];
		snprintf(id, sizeof(id), "##annotation%d", idx);
		if (ImGui::Begin(id, nullptr, INFOFLAGS | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing)) {
			ImGuiWindow *w = ImGui::GetCurrentWindow();
			w->DrawList->AddRectFilled(w->Pos, ImVec2(w->Pos.x + ui::Px(4), w->Pos.y + w->Size.y), ImGui::GetColorU32(lc), ui::Px(10), ImDrawFlags_RoundCornersLeft);
			ui::PushFont(ui::GetFonts().body, size);
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + boxw - 2 * pad - ui::Px(4));
			ImGui::PushStyleColor(ImGuiCol_Text, tc);
			ImGui::TextUnformatted(sn->Text());
			ImGui::PopStyleColor();
			ImGui::PopTextWrapPos();
			ui::PopFont();
			g_noteBoxes.push_back(ImVec4(w->Pos.x, w->Pos.y, w->Pos.x + w->Size.x, w->Pos.y + w->Size.y));
		}
		ImGui::End();
		ImGui::PopStyleColor(2);
		ImGui::PopStyleVar(2);
	}
};

// =======================================================================
// class MenuInfoBar
// =======================================================================

MenuInfoBar::MenuInfoBar ()
{
	dynMenu  = std::make_unique<DynamicMenuBar>();
	infoFps  = std::make_unique<InfoFrameRate>();
	infoTime = std::make_unique<InfoTime>(infoFps.get());
	infoTgt  = std::make_unique<InfoTarget>(infoFps.get());
	oapiOpenDialog(dynMenu.get());
	oapiOpenDialog(infoTime.get());
	oapiOpenDialog(infoTgt.get());
	camLabel = std::make_unique<CameraModeLabel>();
	oapiOpenDialog(camLabel.get());
	notes = std::make_unique<AnnotationPanels>();
	oapiOpenDialog(notes.get());
	banners = std::make_unique<EventBanners>();
	oapiOpenDialog(banners.get());
}

MenuInfoBar::~MenuInfoBar ()
{
}
void MenuInfoBar::RegisterMenuItem(const char *label, const char *imagepath, int id, CustomFunc func, void *context)
{
	dynMenu->AddMenuItem(label, imagepath, id, func, context);
}

void MenuInfoBar::UnregisterMenuItem(int id)
{
	dynMenu->DelMenuItem(id);
}
