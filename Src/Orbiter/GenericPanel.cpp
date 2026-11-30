// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [panels] A definition vessel's 2D instrument panels (GenericPanel.h).
// All graphics are drawn here from the widgets' settings with the
// Sketchpad (version 4: anti-aliased fills and strokes at fractional
// positions), in panel units scaled to the plate texture.

#include "GenericPanel.h"
#include "GenericBehaviour.h"
#include "DrawAPI.h"
#include "Pane.h"
#include "Panel2D.h"
#include "UiAnchor.h"
#include "Log.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>
#include "Orbiter.h"

extern Pane *g_pane;
extern Orbiter *g_pOrbiter;

using namespace vdef;
using namespace vdef::cockpit;

namespace generic_vessel {

namespace {

const double PI = 3.14159265358979323846;

// Sketchpad colours: 0xAABBGGRR, alpha in the top byte (version 4; 0 also opaque)
// [relight] a stable hash (FNV-1a: the same on every platform): a widget's sprites' variants
uint32_t Fnv (const std::string &t) { uint32_t h = 2166136261u; for (unsigned char ch : t) h = (h ^ ch) * 16777619u; return h; }
DWORD C (int r, int g, int b, int a = 255) { return (DWORD)r | ((DWORD)g << 8) | ((DWORD)b << 16) | ((DWORD)(a >= 255 ? 0 : std::max(1, a)) << 24); }

struct Rgb { int r, g, b; };

// The light colours of lamps, legends and readouts
Rgb Light (const std::string &c, const Rgb &def)
{
	if (c == "amber") return {255, 176, 46};
	if (c == "red")   return {255, 66, 52};
	if (c == "green") return {96, 236, 120};
	if (c == "white") return {244, 242, 228};
	if (c == "blue")  return {96, 170, 255};
	return def;
}

// The mission-control UI theme's palette (UiTheme.cpp, sRGB): the flat set
const Rgb T_PANEL{16, 26, 44}, T_WINDOW{12, 19, 34}, T_RAISED{23, 34, 58}, T_LINE{38, 53, 79}, T_TEXT{230, 236, 245},
	T_DIM{143, 157, 184}, T_FAINT{86, 99, 125}, T_ACCENT{76, 195, 255}, T_CAUTION{255, 176, 32}, T_WARN{255, 90, 90}, T_OK{61, 220, 151};

// the flat set's light colours
Rgb ThemeLight (const std::string &c, const Rgb &def)
{
	if (c == "amber") return T_CAUTION;
	if (c == "red")   return T_WARN;
	if (c == "green") return T_OK;
	if (c == "white") return T_TEXT;
	if (c == "blue")  return T_ACCENT;
	return def;
}

// The plate's looks: the style picks the drawing set (grey: the classic
// spacecraft panel; dark: flat, as the mission-control UI theme)
struct Plate {
	Rgb plate, edge, ink, inkLit;
	bool flat;
};
Plate PlateOf (const std::string &style)
{
	if (style == "dark") return {T_PANEL, T_LINE, T_DIM, T_TEXT, true};
	return {{86, 91, 96}, {52, 55, 59}, {236, 236, 228}, {255, 236, 196}, false}; // grey
}
DWORD C (const Rgb &c, int a = 255) { return C(c.r, c.g, c.b, a); }

const Rgb BEZEL{30, 31, 33}, FACE{13, 13, 14}, METAL{196, 198, 201}, METAL_DK{112, 115, 119}, AMBER{255, 170, 40}, RED{232, 54, 44};

// "1.5k"-free tick numbers: %g, short
std::string Num (double x)
{
	char b[32];
	if (std::fabs(x) < 1e-9) x = 0;
	snprintf(b, sizeof(b), "%g", x);
	return b;
}

// A round step for a scale over span with about n intervals (1, 2, 2.5, 5 x 10^k)
double NiceStep (double span, int n)
{
	double raw = span / std::max(1, n);
	double p = std::pow(10.0, std::floor(std::log10(raw)));
	for (double m : {1.0, 2.0, 2.5, 5.0, 10.0}) if (m * p >= raw * 0.999) return m * p;
	return 10 * p;
}

} // namespace

// =======================================================================
// The classic style's sprites (out/vessel-format/impl9-panels/ART-SPEC.md):
// atlas pages and their index, Textures/Panels/Classic/atlas.json

struct SpriteAtlas {
	struct Sprite {
		int page = 0;
		RECT r{0, 0, 0, 0};
		int slice[4] = {0, 0, 0, 0};  // 9-slice margins [px] (0: none)
		double content[4] = {0, 0, 0, 0}; // [px] in the sprite
		bool hasContent = false;
	};
	std::vector<SURFHANDLE> pages;
	std::map<std::string, Sprite> sprites;
	std::map<std::string, int> variants; // [relight] wear variants: <name>~1 ... (ART-SPEC v2, 3)
	bool relit = false;              // [relight] the pages carry material maps (ART-SPEC v2)
	double ppm = 8;                  // sprite pixels a mm
	bool ok = false;
	mutable std::set<std::string> warned;

	void Load ()
	{
		std::string path = g_pOrbiter->TexPath("Panels/Classic/atlas", ".json");
		std::ifstream in(path);
		if (!in) { LOGOUT_WARN("Panels: no classic sprite atlas (%s): the classic panels are drawn without sprites", path.c_str()); return; }
		vdef::json j;
		try { j = vdef::json::parse(in, nullptr, true, true); }
		catch (const std::exception &e) { LOGOUT_WARN("Panels: %s: %s", path.c_str(), e.what()); return; }
		ppm = j.value("pxPerMm", 8.0);
		for (const auto &pg : j.value("pages", vdef::json::array())) {
			std::string name = "Panels/Classic/" + pg.get<std::string>();
			SURFHANDLE h = oapiLoadTexture(name.c_str());
			if (!h) { LOGOUT_WARN("Panels: cannot load the sprite page %s", name.c_str()); for (SURFHANDLE x : pages) oapiReleaseTexture(x); pages.clear(); return; }
			pages.push_back(h);
		}
		auto it = j.find("sprites");
		if (it == j.end() || !it->is_object()) return;
		for (auto s = it->begin(); s != it->end(); ++s) {
			const vdef::json &e = s.value();
			Sprite sp;
			sp.page = e.value("page", 0);
			if (sp.page < 0 || sp.page >= (int)pages.size() || !e.contains("rect") || e["rect"].size() != 4) continue;
			const vdef::json &r = e["rect"];
			sp.r = {(LONG)r[0].get<double>(), (LONG)r[1].get<double>(), (LONG)(r[0].get<double>() + r[2].get<double>()), (LONG)(r[1].get<double>() + r[3].get<double>())};
			if (e.contains("slice") && e["slice"].size() == 4) for (int i = 0; i < 4; i++) sp.slice[i] = (int)e["slice"][i].get<double>();
			if (e.contains("content") && e["content"].size() == 4) { for (int i = 0; i < 4; i++) sp.content[i] = e["content"][i].get<double>(); sp.hasContent = true; }
			sprites[s.key()] = sp;
		}
		ok = !pages.empty();
		if (j.contains("variants") && j["variants"].is_object()) // [relight]
			for (auto v = j["variants"].begin(); v != j["variants"].end(); ++v) if (v.value().is_number()) variants[v.key()] = std::max(1, v.value().get<int>());
		relit = j.value("relit", false);
		LOGOUT("Panels: classic sprite atlas: %d sprites on %d pages (%g px/mm)%s%s", (int)sprites.size(), (int)pages.size(), ppm,
			j.value("placeholder", false) ? " (placeholders)" : "", relit ? ", lit live" : "");
	}
	~SpriteAtlas () { for (SURFHANDLE x : pages) oapiReleaseTexture(x); }
	const Sprite *Get (const std::string &name) const
	{
		auto it = sprites.find(name);
		if (it != sprites.end()) return &it->second;
		if (warned.insert(name).second) LOGOUT_WARN("Panels: the classic sprite %s is missing: its widgets are drawn without sprites", name.c_str());
		return nullptr;
	}
	// [relight] a sprite or nullptr, without the warning (optional sprites: the dial's flange)
	const Sprite *Find (const std::string &name) const { auto it = sprites.find(name); return it != sprites.end() ? &it->second : nullptr; }
	// [subpanel] an optional sprite of ART-SPEC v2 section 4 (sub-panels, fasteners, lens glass): nullptr when the
	// atlas has none, and the widget is drawn as without it. ORBITER_PANEL_NO_EXTRAS=1 hides them all (the tests'
	// way to an atlas without them)
	const Sprite *Extra (const std::string &name) const
	{
		static const bool none = [] { const char *e = getenv("ORBITER_PANEL_NO_EXTRAS"); return e && *e == '1'; }();
		return none || !ok ? nullptr : Find(name);
	}
	// [relight] the variant a widget (seed) shows of a sprite: <name>~k, k = seed mod its count (0: the plain name)
	std::string Variant (const std::string &name, uint32_t seed) const
	{
		auto it = variants.find(name);
		if (it == variants.end() || it->second < 2) return name;
		int k = (int)(seed % (uint32_t)it->second);
		std::string v = name + "~" + std::to_string(k);
		return k && Find(v) ? v : name;
	}
	double W (const Sprite &s) const { return (double)(s.r.right - s.r.left); }
	double H (const Sprite &s) const { return (double)(s.r.bottom - s.r.top); }
};

// =======================================================================
// Drawing in panel units

struct PanelPainter {
	oapi::Sketchpad *k;
	double s;                        // pixels per unit
	std::map<std::pair<int, int>, oapi::Font*> *fonts; // (the owner's: pixel height, bold | mono << 1)
	Plate pl;
	bool lit;                        // backlit legends

	float X (double u) const { return (float)(u * s); }
	DWORD Ink () const { const Rgb &c = lit ? pl.inkLit : pl.ink; return C(c.r, c.g, c.b); }

	void Brush (DWORD c) { k->SetPen(nullptr); k->QuickBrush(c); }
	void Fill (const std::vector<oapi::FVECTOR2> &p, DWORD c)
	{
		if (p.size() < 3) return;
		k->SetPen(nullptr); k->QuickBrush(Sh(c));
		k->PolygonF(p.data(), (int)p.size());
	}
	void Stroke (const std::vector<oapi::FVECTOR2> &p, double width, DWORD c, bool closed = false)
	{
		if (p.size() < 2) return;
		k->SetBrush(nullptr);
		k->QuickPen(Sh(c), (float)std::max(0.5, width * s));
		k->PolylineF(p.data(), (int)p.size(), closed);
	}
	oapi::FVECTOR2 P (double x, double y) const { return oapi::FVECTOR2(X(x), X(y)); }
	void Rect (double x, double y, double w, double h, DWORD c)
	{
		Fill({P(x, y), P(x + w, y), P(x + w, y + h), P(x, y + h)}, c);
	}
	void RectLine (double x, double y, double w, double h, double width, DWORD c)
	{
		Stroke({P(x, y), P(x + w, y), P(x + w, y + h), P(x, y + h)}, width, c, true);
	}
	std::vector<oapi::FVECTOR2> RoundPts (double x, double y, double w, double h, double r) const
	{
		r = std::min(r, 0.5 * std::min(w, h));
		std::vector<oapi::FVECTOR2> p;
		const int n = 6;
		const double cx[4] = {x + w - r, x + w - r, x + r, x + r}, cy[4] = {y + r, y + h - r, y + h - r, y + r};
		const double a0[4] = {-PI / 2, 0, PI / 2, PI};
		for (int c = 0; c < 4; c++)
			for (int i = 0; i <= n; i++) {
				double a = a0[c] + (PI / 2) * i / n;
				p.push_back(P(cx[c] + r * std::cos(a), cy[c] + r * std::sin(a)));
			}
		return p;
	}
	void Round (double x, double y, double w, double h, double r, DWORD c) { Fill(RoundPts(x, y, w, h, r), c); }
	void RoundLine (double x, double y, double w, double h, double r, double width, DWORD c) { Stroke(RoundPts(x, y, w, h, r), width, c, true); }
	std::vector<oapi::FVECTOR2> CirclePts (double cx, double cy, double r) const
	{
		int n = std::clamp((int)(r * s * 0.8), 24, 160);
		std::vector<oapi::FVECTOR2> p(n);
		for (int i = 0; i < n; i++) { double a = 2 * PI * i / n; p[i] = P(cx + r * std::cos(a), cy + r * std::sin(a)); }
		return p;
	}
	void Circle (double cx, double cy, double r, DWORD c) { Fill(CirclePts(cx, cy, r), c); }
	void Ring (double cx, double cy, double r, double width, DWORD c) { Stroke(CirclePts(cx, cy, r), width, c, true); }
	// an arc [a0, a1] (radians, counter-clockwise, y up as on paper)
	void Arc (double cx, double cy, double r, double a0, double a1, double width, DWORD c)
	{
		int n = std::max(2, (int)(std::fabs(a1 - a0) * r * s / 4) + 2);
		std::vector<oapi::FVECTOR2> p(n);
		for (int i = 0; i < n; i++) { double a = a0 + (a1 - a0) * i / (n - 1); p[i] = P(cx + r * std::cos(a), cy - r * std::sin(a)); }
		Stroke(p, width, c);
	}
	bool mono = false;               // (Text: the next text in the monospaced face)
	const SpriteAtlas *atlas = nullptr; // the classic set's sprites (nullptr: none, or the flat set)
	double mmu = 0.5;                // the plate's mm a panel unit
	// [relight] the classic set lit live (ART-SPEC v2): the sprites by the client, the procedural
	// scales and text by shade (the light on the plate's face); glow: what lights itself (unshaded)
	bool relit = false;
	oapi::SpriteLight light{};
	double shade = 1.0;
	bool glow = false;
	uint32_t seed = 0;               // the widget's (its sprites' variants)
	// set the light (false: the client cannot light sprites: drawn as before)
	bool SetLight (const oapi::SpriteLight *l)
	{
		relit = false, shade = 1.0;
		if (!l || !atlas || !atlas->relit) return false;
		if (!k->SetSpriteLight(l)) return false;
		relit = true, light = *l;
		// (a flat, plate-coloured surface's light: what the scales and text painted on the plate get)
		double nz = std::max(0.0, (double)l->sun[2]);
		auto lum = [](const float c[3]) { return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]; };
		double e = l->sunE * nz + lum(l->flood) * 0.8 + l->cabin + 0.25 * (lum(l->sky) + lum(l->ground))
			+ std::max(0.0, (double)l->up[2]) * lum(l->sky) + std::max(0.0, -(double)l->up[2]) * lum(l->ground);
		shade = std::clamp(e, 0.04, 1.0);
		return true;
	}
	// a colour as lit (sRGB, alpha kept)
	DWORD Sh (DWORD c) const
	{
		if (!relit || glow || shade >= 0.999) return c;
		double f = std::pow(shade, 1.0 / 2.2); // (linear light, sRGB colours)
		auto ch = [&](int sh) { return (DWORD)std::lround(((c >> sh) & 0xFF) * f) << sh; };
		return ch(0) | ch(8) | ch(16) | (c & 0xFF000000);
	}
	// the drop shadow of a turning part: away from the sun when lit, else (+1, +1.5) mm
	double ShX () const { return relit ? -1.5 * light.sun[0] * std::sqrt(std::max(0.0, 1.0 - (double)light.sun[2])) / mmu : 1.0 / mmu; }
	double ShY () const { return relit ? 1.5 * light.sun[1] * std::sqrt(std::max(0.0, 1.0 - (double)light.sun[2])) / mmu : 1.5 / mmu; }
	const SpriteAtlas::Sprite *Get (const char *name) const
	{
		return atlas->Get(atlas->Variant(name, seed));
	}

	// ---- sprites (the classic set) ---------------------------------------------

	// are these sprites all there? (false: draw without sprites)
	bool Has (std::initializer_list<const char*> names) const
	{
		if (!atlas || !atlas->ok) return false;
		for (const char *n : names) if (!atlas->Get(n)) return false;
		return true;
	}
	// a part of a sprite (px rectangle in it) onto a quad (units)
	void Quad (const SpriteAtlas::Sprite &sp, double sx0, double sy0, double sx1, double sy1, const oapi::FVECTOR2 q[4])
	{
		RECT r = {(LONG)(sp.r.left + sx0), (LONG)(sp.r.top + sy0), (LONG)(sp.r.left + sx1), (LONG)(sp.r.top + sy1)};
		if (r.right <= r.left || r.bottom <= r.top) return;
		k->CopyTetragon(atlas->pages[sp.page], &r, q);
	}
	// the sprite into the rectangle (units)
	void Spr (const char *name, double x, double y, double w, double h)
	{
		const SpriteAtlas::Sprite *sp = Get(name);
		if (!sp) return;
		oapi::FVECTOR2 q[4] = {P(x, y), P(x + w, y), P(x + w, y + h), P(x, y + h)};
		Quad(*sp, 0, 0, atlas->W(*sp), atlas->H(*sp), q);
	}
	// the sprite w x h (units) centred on (cx, cy), turned by a [rad] clockwise
	void SprRot (const char *name, double cx, double cy, double w, double h, double a)
	{
		const SpriteAtlas::Sprite *sp = Get(name);
		if (!sp) return;
		double c = std::cos(a), n = std::sin(a), hw = w / 2, hh = h / 2;
		auto at = [&](double x, double y) { return P(cx + x * c - y * n, cy + x * n + y * c); };
		oapi::FVECTOR2 q[4] = {at(-hw, -hh), at(hw, -hh), at(hw, hh), at(-hw, hh)};
		Quad(*sp, 0, 0, atlas->W(*sp), atlas->H(*sp), q);
	}
	// sprite pixels to panel units
	double PxU (double px) const { return px / atlas->ppm / mmu; }
	// a 9-slice sprite stretched over the rectangle (units); its margins at their size
	void Slice9 (const char *name, double x, double y, double w, double h)
	{
		const SpriteAtlas::Sprite *sp = Get(name);
		if (!sp) return;
		double sw = atlas->W(*sp), sh = atlas->H(*sp);
		double l = sp->slice[0], t = sp->slice[1], r = sp->slice[2], b = sp->slice[3];
		double L = std::min(PxU(l), w / 2), T = std::min(PxU(t), h / 2), R = std::min(PxU(r), w / 2), B = std::min(PxU(b), h / 2);
		const double sx[4] = {0, l, sw - r, sw}, sy[4] = {0, t, sh - b, sh};
		const double dx[4] = {x, x + L, x + w - R, x + w}, dy[4] = {y, y + T, y + h - B, y + h};
		for (int i = 0; i < 3; i++)
			for (int j = 0; j < 3; j++) {
				oapi::FVECTOR2 q[4] = {P(dx[i], dy[j]), P(dx[i + 1], dy[j]), P(dx[i + 1], dy[j + 1]), P(dx[i], dy[j + 1])};
				Quad(*sp, sx[i], sy[j], sx[i + 1], sy[j + 1], q);
			}
	}
	// a 9-slice sprite's content rectangle when stretched over (x, y, w, h)
	void Content (const char *name, double x, double y, double w, double h, double &cx, double &cy, double &cw, double &ch)
	{
		cx = x, cy = y, cw = w, ch = h;
		const SpriteAtlas::Sprite *sp = atlas->Get(name);
		if (!sp || !sp->hasContent) return;
		double sw = atlas->W(*sp), sh = atlas->H(*sp);
		double l = sp->content[0], t = sp->content[1], r = sw - sp->content[0] - sp->content[2], b = sh - sp->content[1] - sp->content[3];
		if (sp->slice[0] || sp->slice[1]) { // (stretched: the insets keep their size)
			cx = x + PxU(l); cy = y + PxU(t); cw = w - PxU(l) - PxU(r); ch = h - PxU(t) - PxU(b);
		} else { // (scaled with the sprite)
			cx = x + w * l / sw; cy = y + h * t / sh; cw = w * sp->content[2] / sw; ch = h * sp->content[3] / sh;
		}
	}
	// the plate's paint tiled over a rectangle (units)
	void PlateTiles (double x, double y, double w, double h)
	{
		const SpriteAtlas::Sprite *sp = atlas->Get("plate_grey");
		if (!sp) return;
		double tw = PxU(atlas->W(*sp)), th = PxU(atlas->H(*sp));
		for (double ty = std::floor(y / th) * th; ty < y + h; ty += th)
			for (double tx = std::floor(x / tw) * tw; tx < x + w; tx += tw) {
				double x0 = std::max(x, tx), y0 = std::max(y, ty), x1 = std::min(x + w, tx + tw), y1 = std::min(y + h, ty + th);
				if (x1 <= x0 || y1 <= y0) continue;
				oapi::FVECTOR2 q[4] = {P(x0, y0), P(x1, y0), P(x1, y1), P(x0, y1)};
				// (a pixel in from the tile's edges: the filter would reach into the gutter and seam)
				double k0 = (atlas->W(*sp) - 2) / tw, k1 = (atlas->H(*sp) - 2) / th;
				Quad(*sp, 1 + (x0 - tx) * k0, 1 + (y0 - ty) * k1, 1 + (x1 - tx) * k0, 1 + (y1 - ty) * k1, q);
			}
	}
	oapi::Font *Font (double h, bool bold)
	{
		int px = std::max(5, (int)std::lround(h * s));
		auto key = std::make_pair(px, (bold ? 1 : 0) | (mono ? 2 : 0));
		auto it = fonts->find(key);
		if (it != fonts->end()) return it->second;
		oapi::Font *f = oapiCreateFont(px, !mono, mono ? "Mono" : "Sans", bold ? FONT_BOLD : FONT_NORMAL, 0);
		(*fonts)[key] = f;
		return f;
	}
	// text at (x, y): ha -1 left, 0 centre, 1 right; va: y is the text's centre
	double TextW (const std::string &t, double h, bool bold = true)
	{
		k->SetFont(Font(h, bold));
		return k->GetTextWidth(t.c_str(), (int)t.size()) / s;
	}
	void Text (double x, double y, const std::string &t, double h, DWORD c, int ha = 0, bool bold = true, double maxW = 0)
	{
		if (t.empty()) return;
		if (maxW > 0) { // shrink to fit
			double w = TextW(t, h, bold);
			if (w > maxW) h *= maxW / w; // (the validator warns when it gets small)
		}
		k->SetFont(Font(h, bold));
		k->SetTextColor(Sh(c));
		k->SetBackgroundMode(oapi::Sketchpad::BK_TRANSPARENT);
		k->SetTextAlign(ha < 0 ? oapi::Sketchpad::LEFT : ha > 0 ? oapi::Sketchpad::RIGHT : oapi::Sketchpad::CENTER, oapi::Sketchpad::BASELINE);
		// (the baseline a third of the height under the centre: caps sit centred)
		k->Text((int)std::lround(x * s), (int)std::lround((y + 0.36 * h) * s), t.c_str(), (int)t.size());
	}

	// ---- the plate --------------------------------------------------------

	void PlateAll (const vdef::cockpit::Panel &p)
	{
		if (pl.flat) { // flat: the theme's panel with a hairline border
			Rect(0, 0, p.w, p.h, C(T_PANEL));
			RectLine(1, 1, p.w - 2, p.h - 2, 1.2, C(T_LINE));
			return;
		}
		if (Has({"plate_grey", "plate_edge", "plate_screw"})) { // the classic set's sprites
			PlateTiles(0, 0, p.w, p.h);
			Slice9("plate_edge", 0, 0, p.w, p.h);
			double sc = PxU(atlas->W(*atlas->Get("plate_screw")));
			uint32_t s0 = seed;
			for (double sx : {14.0, p.w - 14})
				for (double sy : {14.0, p.h - 14}) { seed = s0 + (uint32_t)(sx * 7 + sy * 13); Spr("plate_screw", sx - sc / 2, sy - sc / 2, sc, sc); } // [relight] (each its variant)
			seed = s0;
			return;
		}
		Rect(0, 0, p.w, p.h, C(pl.plate.r, pl.plate.g, pl.plate.b));
		RectLine(1.5, 1.5, p.w - 3, p.h - 3, 3, C(pl.edge.r, pl.edge.g, pl.edge.b));
		RectLine(4, 4, p.w - 8, p.h - 8, 1, C(std::min(255, pl.plate.r + 22), std::min(255, pl.plate.g + 22), std::min(255, pl.plate.b + 22), 120));
		for (double sx : {14.0, p.w - 14}) // the plate's screws
			for (double sy : {14.0, p.h - 14}) {
				Circle(sx, sy, 5, C(pl.edge.r, pl.edge.g, pl.edge.b));
				Circle(sx, sy, 4, C(150, 153, 157));
				Stroke({P(sx - 3, sy - 1.2), P(sx + 3, sy + 1.2)}, 1.2, C(70, 72, 75));
			}
	}
	void Clear (const Widget &w)
	{
		if (!pl.flat && Has({"plate_grey"})) { PlateTiles(w.x, w.y, w.w, w.h); return; }
		Rect(w.x, w.y, w.w, w.h, C(pl.plate.r, pl.plate.g, pl.plate.b));
	}

	// ---- gauges -------------------------------------------------------------

	// the fraction of the range
	static double Frac (const Widget &w, double x) { return (x - w.lo) / (w.hi - w.lo); }

	struct Zone { double f0, f1; Rgb c; };
	static std::vector<Zone> Zones (const Widget &w)
	{
		std::vector<Zone> z;
		double lo = 0;
		if (w.redBelow) { z.push_back({0, Frac(w, *w.redBelow), RED}); lo = Frac(w, *w.redBelow); }
		if (w.amberBelow) z.push_back({lo, Frac(w, *w.amberBelow), AMBER});
		double hi = 1;
		if (w.redAbove) { z.push_back({Frac(w, *w.redAbove), 1, RED}); hi = Frac(w, *w.redAbove); }
		if (w.amberAbove) z.push_back({Frac(w, *w.amberAbove), hi, AMBER});
		for (auto &x : z) { x.f0 = std::clamp(x.f0, 0.0, 1.0); x.f1 = std::clamp(x.f1, 0.0, 1.0); }
		return z;
	}
	static const Rgb *ZoneAt (const Widget &w, double x)
	{
		if (w.redBelow && x < *w.redBelow) return &RED;
		if (w.redAbove && x > *w.redAbove) return &RED;
		if (w.amberBelow && x < *w.amberBelow) return &AMBER;
		if (w.amberAbove && x > *w.amberAbove) return &AMBER;
		return nullptr;
	}

	void Dial (const Widget &w, double val)
	{
		double R = 0.5 * std::min(w.w, w.h), cx = w.x + 0.5 * w.w, cy = w.y + 0.5 * w.h;
		const bool sp = Has({"dial_bezel", "dial_face", "dial_needle", "dial_needle_shadow", "dial_hub", "dial_glass"});
		if (sp && atlas->Find("dial_flange")) { // [relight] the mounting flange over the square, the dial within 0.8 of it
			Spr("dial_flange", cx - R, cy - R, 2 * R, 2 * R);
			R *= 0.8;
		}
		if (sp) {
			Spr("dial_bezel", cx - R, cy - R, 2 * R, 2 * R);
			Spr("dial_face", cx - R, cy - R, 2 * R, 2 * R);
		} else {
			Circle(cx, cy, R, C(BEZEL.r, BEZEL.g, BEZEL.b));
			Ring(cx, cy, R * 0.955, R * 0.05, C(78, 80, 84));
			Circle(cx, cy, R * 0.905, C(FACE.r, FACE.g, FACE.b));
		}
		auto ang = [](double f) { return (225.0 - 270.0 * f) * PI / 180.0; };
		for (const Zone &z : Zones(w))
			if (z.f1 > z.f0) Arc(cx, cy, R * 0.80, ang(z.f0), ang(z.f1), R * 0.075, C(z.c.r, z.c.g, z.c.b));
		DWORD white = C(236, 236, 230);
		int n = std::clamp(w.ticks, 1, 20);
		for (int i = 0; i <= n; i++) {
			double a = ang((double)i / n), ca = std::cos(a), sa = -std::sin(a);
			Stroke({P(cx + ca * R * 0.70, cy + sa * R * 0.70), P(cx + ca * R * 0.86, cy + sa * R * 0.86)}, R * 0.028, white);
			Text(cx + ca * R * 0.53, cy + sa * R * 0.53, Num(w.lo + (w.hi - w.lo) * i / n), R * 0.14, white, 0, true, R * 0.32);
			if (i < n) {
				double am = ang((i + 0.5) / n), cm = std::cos(am), sm = -std::sin(am);
				Stroke({P(cx + cm * R * 0.77, cy + sm * R * 0.77), P(cx + cm * R * 0.86, cy + sm * R * 0.86)}, R * 0.014, white);
			}
		}
		Text(cx, cy + R * 0.64, w.label, R * 0.15, white, 0, true, R * 1.0);
		Text(cx, cy + R * 0.30, w.unit, R * 0.11, C(170, 170, 164), 0, false, R * 0.8);
		// the needle
		double f = std::clamp(Frac(w, val), -0.03, 1.03);
		if (!std::isfinite(f)) f = 0;
		if (sp) { // the needle turned from straight up; its shadow apart (+1, +1.5 mm)
			double rot = (270.0 * f - 135.0) * PI / 180.0;
			SprRot("dial_needle_shadow", cx + ShX(), cy + ShY(), 2 * R, 2 * R, rot);
			SprRot("dial_needle", cx, cy, 2 * R, 2 * R, rot);
			Spr("dial_hub", cx - 0.17 * R, cy - 0.17 * R, 0.34 * R, 0.34 * R);
			Spr("dial_glass", cx - R, cy - R, 2 * R, 2 * R);
			return;
		}
		double a = ang(f), ux = std::cos(a), uy = -std::sin(a), nx = -uy, ny = ux;
		Fill({P(cx + ux * R * 0.84, cy + uy * R * 0.84), P(cx + nx * R * 0.035, cy + ny * R * 0.035),
		      P(cx - ux * R * 0.16 + nx * R * 0.05, cy - uy * R * 0.16 + ny * R * 0.05),
		      P(cx - ux * R * 0.16 - nx * R * 0.05, cy - uy * R * 0.16 - ny * R * 0.05), P(cx - nx * R * 0.035, cy - ny * R * 0.035)},
			C(244, 244, 236));
		Circle(cx, cy, R * 0.085, C(58, 60, 63));
		Ring(cx, cy, R * 0.085, R * 0.02, C(120, 122, 126));
		// the glass
		Arc(cx, cy, R * 0.86, 100 * PI / 180, 160 * PI / 180, R * 0.05, C(255, 255, 255, 26));
	}

	void Tape (const Widget &w, double val)
	{
		double lab = w.label.empty() ? 0 : std::min(18.0, 0.10 * w.h);
		const bool sp = Has({"tape_bezel", "tape_glass", "tape_pointer"});
		if (!sp) Round(w.x, w.y, w.w, w.h - lab, 4, C(BEZEL.r, BEZEL.g, BEZEL.b));
		double bx = 0.08 * w.w, by = 0.06 * w.w + (w.unit.empty() ? 0 : 12);
		double x0 = w.x + bx, y0 = w.y + by, ww = w.w - 2 * bx, hh = w.h - lab - by - 0.06 * w.w;
		Rect(x0, y0, ww, hh, C(FACE.r, FACE.g, FACE.b));
		Text(w.x + 0.5 * w.w, w.y + 0.06 * w.w + 5, w.unit, 10, C(170, 170, 164), 0, false, w.w - 4);
		double span = w.span > 0 ? w.span : (w.hi - w.lo) / 4;
		double k = hh / span, my = y0 + 0.5 * hh;
		double v = std::isfinite(val) ? std::clamp(val, w.lo, w.hi) : w.lo;
		// zones: a strip at the right
		for (const Zone &z : Zones(w)) {
			double a = w.lo + z.f0 * (w.hi - w.lo), b2 = w.lo + z.f1 * (w.hi - w.lo);
			double ya = std::clamp(my - (b2 - v) * k, y0, y0 + hh), yb = std::clamp(my - (a - v) * k, y0, y0 + hh);
			if (yb > ya) Rect(x0 + ww - 0.12 * ww, ya, 0.12 * ww, yb - ya, C(z.c.r, z.c.g, z.c.b));
		}
		double step = NiceStep(span, 8);
		DWORD white = C(236, 236, 230);
		double th = std::min(13.0, 0.24 * ww);
		for (double t = std::ceil((v - span / 2) / step) * step; t <= v + span / 2 + 1e-9; t += step) {
			if (t < w.lo - 1e-9 || t > w.hi + 1e-9) continue;
			double y = my - (t - v) * k;
			bool major = std::fmod(std::fabs(std::round(t / step)), 2.0) < 0.5;
			Stroke({P(x0, y), P(x0 + (major ? 0.26 : 0.14) * ww, y)}, major ? 1.6 : 1.0, white);
			if (major && y - th * 0.6 > y0 && y + th * 0.6 < y0 + hh)
				Text(x0 + 0.32 * ww, y, Num(t), th, white, -1, true, 0.55 * ww);
		}
		// the pointer and the reading
		if (sp) {
			double m = PxU(atlas->Get("tape_bezel")->slice[0]);
			Stroke({P(x0, my), P(x0 + ww, my)}, 1.0, C(255, 214, 60, 160));
			const SpriteAtlas::Sprite *pt = atlas->Get("tape_pointer");
			double pw = PxU(atlas->W(*pt)), ph = PxU(atlas->H(*pt));
			Spr("tape_pointer", x0, my - ph / 2, pw, ph);
			Slice9("tape_bezel", x0 - m, y0 - m, ww + 2 * m, hh + 2 * m);
			Slice9("tape_glass", x0 - m, y0 - m, ww + 2 * m, hh + 2 * m);
		} else {
			Fill({P(x0, my - 5), P(x0 + 8, my), P(x0, my + 5)}, C(255, 214, 60));
			Stroke({P(x0, my), P(x0 + ww, my)}, 1.0, C(255, 214, 60, 160));
		}
		Text(w.x + 0.5 * w.w, w.y + w.h - 0.5 * lab, w.label, lab * 0.78, Ink(), 0, true, w.w);
	}

	void Bar (const Widget &w, double val)
	{
		bool vert = w.h >= w.w;
		double lab = w.label.empty() ? 0 : std::min(16.0, (vert ? 0.11 * w.h : 0.4 * w.h));
		double fx, fy, fw, fh;
		if (vert) { fw = std::min(0.45 * w.w, 26.0); fx = w.x + w.w - fw - 2; fy = w.y + 3; fh = w.h - lab - 6; }
		else { fh = std::min(0.45 * (w.h - lab), 22.0); fx = w.x + 3; fy = w.y + 3; fw = w.w - 6; }
		const bool sp = Has({"bar_slot", "bar_glass"});
		if (!sp) Rect(fx - 2, fy - 2, fw + 4, fh + 4, C(BEZEL.r, BEZEL.g, BEZEL.b));
		Rect(fx, fy, fw, fh, C(FACE.r, FACE.g, FACE.b));
		double f = std::isfinite(val) ? std::clamp(Frac(w, val), 0.0, 1.0) : 0;
		const Rgb *z = ZoneAt(w, val);
		Rgb c = z ? *z : Rgb{226, 228, 222};
		if (vert) Rect(fx + 2, fy + fh - f * fh, fw - 4, f * fh, C(c.r, c.g, c.b));
		else Rect(fx, fy + 2, f * fw, fh - 4, C(c.r, c.g, c.b));
		if (sp) {
			double m = PxU(atlas->Get("bar_slot")->slice[0]) * 0.6;
			Slice9("bar_slot", fx - m, fy - m, fw + 2 * m, fh + 2 * m);
			Slice9("bar_glass", fx - m, fy - m, fw + 2 * m, fh + 2 * m);
		}
		for (const Zone &zn : Zones(w)) { // zone marks beside the slot
			if (vert) Rect(fx - 5, fy + fh - zn.f1 * fh, 2.5, (zn.f1 - zn.f0) * fh, C(zn.c.r, zn.c.g, zn.c.b));
			else Rect(fx + zn.f0 * fw, fy + fh + 2.5, (zn.f1 - zn.f0) * fw, 2.5, C(zn.c.r, zn.c.g, zn.c.b));
		}
		int n = std::clamp(w.ticks, 1, 20);
		DWORD ink = Ink();
		for (int i = 0; i <= n; i++) {
			double t = (double)i / n;
			if (vert) {
				double y = fy + fh - t * fh;
				Stroke({P(fx - 9, y), P(fx - 3, y)}, 1.2, ink);
				if (w.x < fx - 14) Text(fx - 11, y, Num(w.lo + (w.hi - w.lo) * t), std::min(11.0, fh / (n + 1) * 0.9), ink, 1, false, fx - 12 - w.x);
			} else {
				double x = fx + t * fw;
				Stroke({P(x, fy + fh + 6), P(x, fy + fh + 11)}, 1.2, ink);
			}
		}
		Text(w.x + 0.5 * w.w, w.y + w.h - 0.5 * lab, w.label, lab * 0.8, ink, 0, true, w.w + 8);
	}

	// seven segments: a..g (top, top right, bottom right, bottom, bottom left, top left, middle)
	void Segments (double x, double y, double cw, double ch, int mask, DWORD on, DWORD off)
	{
		double t = 0.16 * cw, g = 0.04 * cw;
		auto hseg = [&](double yy, bool lit) {
			Fill({P(x + t * 0.5 + g, yy), P(x + t + g, yy - t / 2), P(x + cw - t - g, yy - t / 2), P(x + cw - t * 0.5 - g, yy),
			      P(x + cw - t - g, yy + t / 2), P(x + t + g, yy + t / 2)}, lit ? on : off);
		};
		auto vseg = [&](double xx, double ya, double yb, bool lit) {
			Fill({P(xx, ya + g), P(xx + t / 2, ya + t / 2 + g), P(xx + t / 2, yb - t / 2 - g), P(xx, yb - g),
			      P(xx - t / 2, yb - t / 2 - g), P(xx - t / 2, ya + t / 2 + g)}, lit ? on : off);
		};
		hseg(y + t / 2, mask & 1);
		vseg(x + cw - t / 2, y + t / 2, y + ch / 2, mask & 2);
		vseg(x + cw - t / 2, y + ch / 2, y + ch - t / 2, mask & 4);
		hseg(y + ch - t / 2, mask & 8);
		vseg(x + t / 2, y + ch / 2, y + ch - t / 2, mask & 16);
		vseg(x + t / 2, y + t / 2, y + ch / 2, mask & 32);
		hseg(y + ch / 2, mask & 64);
	}

	void Number (const Widget &w, double val)
	{
		double lab = w.label.empty() ? 0 : std::min(16.0, 0.30 * w.h);
		Text(w.x + 0.5 * w.w, w.y + 0.5 * lab, w.label, lab * 0.8, Ink(), 0, true, w.w);
		double y0 = w.y + lab, h = w.h - lab;
		const std::string gc = w.colour.empty() ? "green" : w.colour;
		const bool sp = Has({"readout_window", "readout_glass", ("seg_" + gc + "_ghost").c_str(), ("seg_" + gc + "_8").c_str()});
		if (sp) Slice9("readout_window", w.x, y0, w.w, h);
		else {
			Round(w.x, y0, w.w, h, 3, C(BEZEL.r, BEZEL.g, BEZEL.b));
			Rect(w.x + 3, y0 + 3, w.w - 6, h - 6, C(8, 9, 8));
		}
		Rgb lc = Light(w.colour, {96, 236, 120});
		DWORD on = C(lc.r, lc.g, lc.b), off = C(lc.r, lc.g, lc.b, 14);
		double uw = w.unit.empty() ? 0 : std::min(0.28 * w.w, TextW(w.unit, 0.32 * h, false) + 6);
		if (uw > 0) Text(w.x + w.w - 5, y0 + 0.5 * h, w.unit, 0.30 * h, C(170, 170, 164), 1, false, uw);
		// the digits
		char buf[64];
		if (!std::isfinite(val)) snprintf(buf, sizeof(buf), "-");
		else snprintf(buf, sizeof(buf), "%.*f", std::clamp(w.decimals, 0, 6), val);
		std::string t = buf;
		int nd = 0;
		for (char c : t) if (c != '.') nd++;
		int width = w.digits > 0 ? w.digits : std::max(nd, (int)Num(std::max(std::fabs(w.lo), std::fabs(w.hi))).size() + (w.lo < 0 ? 1 : 0) + (w.decimals > 0 ? w.decimals + 1 : 0) - (w.decimals > 0 ? 1 : 0));
		if (nd > width) { t = std::string(width, '-'); nd = width; }
		double ch = 0.62 * h, cw = std::min(0.55 * ch, (w.w - 12 - uw) / std::max(1, width) * 0.86), gap = cw * 0.22;
		double x = w.x + w.w - 6 - uw - (cw + gap) * width, y = y0 + 0.5 * h - 0.5 * ch;
		if (sp) { // the glyph sprites (a cell 6 x 10 mm: its glyph 8 mm high), set close
			double gh = std::min(ch / 0.8, (w.w - 12 - uw) / std::max(1, width) / 0.6 / 0.92), gw = gh * 0.6, gy = y0 + 0.5 * h - 0.5 * gh;
			cw = gw * 0.92; gap = 0;
			x = w.x + w.w - 6 - uw - cw * width;
			auto glyph = [&](const std::string &g, double gx) { std::string n = "seg_" + gc + "_" + g; if (atlas->Get(n)) Spr(n.c_str(), gx, gy, gw, gh); };
			for (int i = 0; i < width - nd; i++, x += cw + gap) glyph("ghost", x - (gw - cw) / 2);
			for (size_t i = 0; i < t.size(); i++) {
				char c = t[i];
				if (c == '.') continue;
				glyph("ghost", x - (gw - cw) / 2);
				if (c >= '0' && c <= '9') glyph(std::string(1, c), x - (gw - cw) / 2);
				else if (c == '-') glyph("minus", x - (gw - cw) / 2);
				if (i + 1 < t.size() && t[i + 1] == '.') glyph("dp", x - (gw - cw) / 2 + gap * 0.6);
				x += cw + gap;
			}
			Slice9("readout_glass", w.x, y0, w.w, h);
			return;
		}
		static const int SEG[10] = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
		for (int i = 0; i < width - nd; i++, x += cw + gap) Segments(x, y, cw, ch, 0, on, off);
		for (size_t i = 0; i < t.size(); i++) {
			char c = t[i];
			if (c == '.') continue;
			int mask = c >= '0' && c <= '9' ? SEG[c - '0'] : c == '-' ? 64 : 0;
			Segments(x, y, cw, ch, mask, on, off);
			if (i + 1 < t.size() && t[i + 1] == '.') Circle(x + cw + gap * 0.5, y + ch - 0.08 * cw, 0.09 * cw, on);
			x += cw + gap;
		}
	}

	void LampFace (double x, double y, double w, double h, const std::string &text, const std::string &colour, bool on)
	{
		const std::string lname = on ? "lamp_" + (colour.empty() ? std::string("amber") : colour) + "_on" : std::string("lamp_off");
		if (Has({lname.c_str()})) {
			Slice9(lname.c_str(), x, y, w, h);
			double lx, ly, lw, lh;
			Content(lname.c_str(), x, y, w, h, lx, ly, lw, lh);
			Text(lx + 0.5 * lw, ly + 0.5 * lh, text, std::min(0.62 * lh, 14.0), on ? C(30, 22, 12) : C(104, 104, 98), 0, true, lw - 4);
			if (atlas->Extra("lamp_glass")) Slice9("lamp_glass", x, y, w, h); // [subpanel] (the lens's glass over the legend)
			return;
		}
		Round(x, y, w, h, 3, C(22, 22, 22));
		Rgb lc = Light(colour, {255, 176, 46});
		if (on) {
			Round(x + 1.5, y + 1.5, w - 3, h - 3, 2.5, C(lc.r, lc.g, lc.b, 90));
			Round(x + 3.5, y + 3.5, w - 7, h - 7, 2, C(lc.r, lc.g, lc.b));
			Round(x + 3.5, y + 3.5, w - 7, (h - 7) * 0.45, 2, C(255, 255, 255, 40));
			Text(x + 0.5 * w, y + 0.5 * h, text, std::min(0.36 * h, 14.0), C(30, 22, 12), 0, true, w - 10);
		} else {
			Round(x + 3.5, y + 3.5, w - 7, h - 7, 2, C(46, 46, 44));
			Text(x + 0.5 * w, y + 0.5 * h, text, std::min(0.36 * h, 14.0), C(104, 104, 98), 0, true, w - 10);
		}
	}
	void Lamp (const Widget &w, bool on) { LampFace(w.x, w.y, w.w, w.h, w.label, w.colour, on); }
	void Warnings (const Widget &w, const std::vector<bool> &on)
	{
		int cols = w.columns > 0 ? w.columns : 4;
		int rows = std::max(1, ((int)w.cells.size() + cols - 1) / cols);
		if (Has({"warn_frame"})) Slice9("warn_frame", w.x, w.y, w.w, w.h);
		else Round(w.x, w.y, w.w, w.h, 4, C(BEZEL.r, BEZEL.g, BEZEL.b));
		double cw = (w.w - 8) / cols, ch = (w.h - 8) / rows;
		for (size_t i = 0; i < w.cells.size(); i++) {
			int r = (int)i / cols, c = (int)i % cols;
			LampFace(w.x + 4 + c * cw + 1, w.y + 4 + r * ch + 1, cw - 2, ch - 2, w.cells[i].label, w.cells[i].colour, i < on.size() && on[i]);
		}
	}

	// ---- controls -----------------------------------------------------------

	// a toggle switch seen from the front: pos 0 top .. n-1 bottom
	// the switch's layout: label, the position names, the handle's centre and size
	struct ToggleGeo { double th, ph, top, bot, cx, cy, r; };
	static ToggleGeo TGeo (const Widget &w, int n, bool guarded)
	{
		ToggleGeo g;
		g.th = std::clamp(0.24 * std::min(w.w, 50.0), 9.0, 15.0);
		g.ph = std::clamp(0.2 * std::min(w.w, 50.0), 8.0, 12.0);
		g.top = w.y + g.th * 1.2 + (guarded ? 0.10 * w.h : 0) + g.ph * 1.2;
		g.bot = w.y + w.h - g.ph * 1.2;
		g.r = std::min(0.34 * std::min(w.w, 50.0), 0.22 * (g.bot - g.top));
		g.cx = n == 3 ? w.x + std::min(0.5 * w.w, g.r * 1.45 + 2) : w.x + 0.5 * w.w; // (3 positions: the middle name to the right)
		g.cy = 0.5 * (g.top + g.bot);
		return g;
	}
	static std::vector<std::string> Names (const Widget &w, int n)
	{
		if (!w.labels.empty()) return w.labels;
		return n == 3 ? std::vector<std::string>{"", "", ""} : std::vector<std::string>{w.invert ? "OFF" : "ON", w.invert ? "ON" : "OFF"};
	}

	void Toggle (const Widget &w, int pos, int n, bool guarded, bool coverOpen, bool enabled)
	{
		DWORD ink = Ink();
		ToggleGeo g = TGeo(w, n, guarded);
		double th = g.th, ph = g.ph, top = g.top, bot = g.bot, cx = g.cx, cy = g.cy, r = g.r;
		Text(w.x + 0.5 * w.w, w.y + 0.55 * th, w.label, th, ink, 0, true, w.w);
		std::vector<std::string> names = Names(w, n);
		Text(cx, top - 0.65 * ph, names.front(), ph, ink, 0, false, w.w);
		Text(cx, bot + 0.65 * ph, names.back(), ph, ink, 0, false, w.w);
		if (n == 3 && names.size() == 3) Text(cx + r * 1.3, cy, names[1], ph, ink, -1, false, w.x + w.w - cx - r * 1.3);
		if (Has({"switch_nut", "switch_bat_up", "switch_bat_centre", "switch_bat_down", "guard_closed", "guard_open"})) {
			// the sprites share one cell 32 x 64 mm centred on the nut (17 mm across its flats);
			// the bat (its tip about 26.5 mm out) kept clear of the position names
			double k = std::min(2 * r / 17.0, (0.5 * (bot - top) - 2) / 26.5), cw = 32 * k, chh = 64 * k;
			Spr("switch_nut", cx - cw / 2, cy - chh / 2, cw, chh);
			Spr(n == 3 && pos == 1 ? "switch_bat_centre" : pos == 0 ? "switch_bat_up" : "switch_bat_down", cx - cw / 2, cy - chh / 2, cw, chh);
			if (guarded) Spr(coverOpen ? "guard_open" : "guard_closed", cx - cw / 2, cy - chh / 2, cw, chh);
			(void)enabled;
			return;
		}
		// the nut and its washer
		Circle(cx, cy, r * 1.25, C(40, 41, 44));
		std::vector<oapi::FVECTOR2> hex;
		for (int i = 0; i < 6; i++) { double a = PI / 6 + i * PI / 3; hex.push_back(P(cx + r * std::cos(a), cy + r * std::sin(a))); }
		Fill(hex, C(150, 153, 158));
		Stroke(hex, 0.8, C(90, 92, 96), true);
		Circle(cx, cy, r * 0.55, C(110, 113, 117));
		// the bat handle
		double L = 0.5 * (bot - top) - 2;
		DWORD body = enabled ? C(METAL.r, METAL.g, METAL.b) : C(150, 150, 150), edge = C(METAL_DK.r, METAL_DK.g, METAL_DK.b);
		if (n == 3 && pos == 1) { // centred: pointing at the viewer
			Circle(cx, cy, r * 0.48, body);
			Ring(cx, cy, r * 0.48, 1.0, edge);
			Circle(cx - r * 0.12, cy - r * 0.12, r * 0.18, C(255, 255, 255, 120));
		} else {
			double dir = pos == 0 ? -1 : 1;
			double bw = r * 0.34, tw = r * 0.52;
			std::vector<oapi::FVECTOR2> h = {P(cx - bw, cy), P(cx - tw, cy + dir * L * 0.82), P(cx + tw, cy + dir * L * 0.82), P(cx + bw, cy)};
			Fill(h, body);
			Stroke(h, 1.0, edge, true);
			Stroke({P(cx - bw * 0.3, cy + dir * L * 0.1), P(cx - tw * 0.35, cy + dir * L * 0.78)}, 1.2, C(255, 255, 255, 150));
			// the rounded tip
			double ty = cy + dir * L * 0.82;
			Fill(CirclePts(cx, ty, tw), C(228, 229, 231));
			Ring(cx, ty, tw, 1.0, edge);
		}
		if (guarded) {
			DWORD red = C(178, 28, 26), redT = C(196, 36, 32, 190);
			double gx = cx - r * 1.4, gw = r * 2.8;
			if (coverOpen) { // flipped up: its edge above the switch
				Round(gx, top - ph * 1.2 - 0.10 * w.h, gw, 0.08 * w.h, 2, red);
				Stroke({P(gx, top - ph * 1.2 - 0.02 * w.h), P(gx + gw, top - ph * 1.2 - 0.02 * w.h)}, 1.0, C(90, 10, 10));
				(void)bot;
			} else {
				Round(gx, cy - L - 2, gw, 2 * L + 4, 4, redT);
				RoundLine(gx, cy - L - 2, gw, 2 * L + 4, 4, 1.2, red);
				Stroke({P(gx + 3, cy - L + 1), P(gx + gw - 3, cy - L + 1)}, 2.0, C(120, 16, 14)); // (the hinge)
			}
		}
	}

	// a legend push button: a coloured cap round a legend window that lights
	void Button (const Widget &w, bool lit, bool pressed, bool enabled)
	{
		Rgb cap{118, 122, 127}, glow{255, 236, 196};
		const std::string st = w.style.empty() ? "grey" : w.style;
		const std::string bn = "button_" + st + "_" + (pressed ? "pressed" : lit ? "lit" : "off");
		if (Has({bn.c_str()})) { // the cap's sprite in the widget's square; the legend into its window
			if (st == "red") glow = {255, 92, 76};
			else if (st == "green") glow = {120, 255, 150};
			else if (st == "amber") glow = {255, 196, 70};
			else if (st == "blue") glow = {130, 190, 255};
			if (!w.colour.empty()) glow = Light(w.colour, glow);
			double sd = std::min(w.w, w.h), bx = w.x + 0.5 * (w.w - sd), by = w.y + 0.5 * (w.h - sd);
			Spr(bn.c_str(), bx, by, sd, sd);
			double lx, ly, lw, lh;
			Content(bn.c_str(), bx, by, sd, sd, lx, ly, lw, lh);
			this->glow = lit; // [relight] (a lit legend lights itself)
			Text(lx + 0.5 * lw, ly + 0.5 * lh, w.label, std::min(0.36 * lh, 14.0), lit ? C(glow.r, glow.g, glow.b) : C(104, 104, 98), 0, true, lw - 4);
			this->glow = false;
			if (atlas->Extra("button_glass")) Spr("button_glass", bx, by, sd, sd); // [subpanel] (the window's glass over the legend)
			(void)enabled;
			return;
		}
		Round(w.x, w.y, w.w, w.h, 5, C(BEZEL.r, BEZEL.g, BEZEL.b));
		if (st == "red") cap = {168, 38, 34}, glow = {255, 92, 76};
		else if (st == "green") cap = {38, 134, 70}, glow = {120, 255, 150};
		else if (st == "amber") cap = {198, 136, 30}, glow = {255, 196, 70};
		else if (st == "blue") cap = {40, 88, 168}, glow = {130, 190, 255};
		if (!w.colour.empty()) glow = Light(w.colour, glow);
		double in = pressed ? 6.5 : 5;
		double f = pressed ? 0.8 : 1.0;
		if (!enabled) f *= 0.7;
		double cx0 = w.x + in, cy0 = w.y + in, cw = w.w - 2 * in, ch = w.h - 2 * in;
		Round(cx0, cy0, cw, ch, 4, C((int)(cap.r * f), (int)(cap.g * f), (int)(cap.b * f)));
		if (!pressed) Round(cx0 + 1, cy0 + 1, cw - 2, ch * 0.3, 3, C(255, 255, 255, 40));
		// the legend window
		double lx = cx0 + 0.12 * cw, ly = cy0 + 0.26 * ch, lw = 0.76 * cw, lh = 0.48 * ch;
		Round(lx, ly, lw, lh, 2, lit ? C(glow.r / 5, glow.g / 5, glow.b / 5) : C(20, 20, 20));
		if (lit) Round(lx + 1, ly + 1, lw - 2, lh - 2, 2, C(glow.r, glow.g, glow.b, 46));
		Text(w.x + 0.5 * w.w, ly + 0.5 * lh, w.label, std::min(0.36 * lh, 14.0), lit ? C(glow.r, glow.g, glow.b) : C(104, 104, 98), 0, true, lw - 4);
	}

	// a rotary selector (values) or a continuous knob (range): angle of position i
	void Knob (const Widget &w, double val, bool enabled)
	{
		DWORD ink = Ink();
		double lab = w.label.empty() ? 0 : std::min(15.0, 0.14 * w.h);
		double R = 0.5 * std::min(w.w, w.h - lab), cx = w.x + 0.5 * w.w, cy = w.y + 0.5 * (w.h - lab) + 2;
		Text(cx, w.y + w.h - 0.5 * lab, w.label, lab * 0.85, ink, 0, true, w.w + 10);
		size_t n = w.values.size();
		auto ang = [&](double f) { // f 0..1 over the sweep, centred on top
			double sweep = n >= 2 ? std::min(270.0, (n - 1) * 45.0) : 270.0;
			return (90 + sweep / 2 - sweep * f) * PI / 180;
		};
		double f;
		if (n >= 2) {
			size_t best = 0;
			for (size_t i = 1; i < n; i++) if (std::fabs(w.values[i] - val) < std::fabs(w.values[best] - val)) best = i;
			f = (double)best / (n - 1);
			for (size_t i = 0; i < n; i++) {
				double a = ang((double)i / (n - 1)), ca = std::cos(a), sa = -std::sin(a);
				Stroke({P(cx + ca * R * 0.62, cy + sa * R * 0.62), P(cx + ca * R * 0.72, cy + sa * R * 0.72)}, 1.4, ink);
				std::string t = i < w.labels.size() ? w.labels[i] : Num(w.values[i]);
				Text(cx + ca * R * 0.86, cy + sa * R * 0.86, t, R * 0.17, ink, std::fabs(ca) < 0.3 ? 0 : (ca < 0 ? 1 : -1), false, R * 0.9);
			}
		} else {
			f = std::isfinite(val) ? std::clamp(Frac(w, val), 0.0, 1.0) : 0;
			for (int i = 0; i <= 10; i++) {
				double a = ang(i / 10.0), ca = std::cos(a), sa = -std::sin(a);
				Stroke({P(cx + ca * R * (i % 5 ? 0.66 : 0.62), cy + sa * R * (i % 5 ? 0.66 : 0.62)), P(cx + ca * R * 0.72, cy + sa * R * 0.72)}, i % 5 ? 1.0 : 1.6, ink);
			}
			Text(cx - R * 0.6, cy + R * 0.62, Num(w.lo), R * 0.15, ink, 0, false, R * 0.6);
			Text(cx + R * 0.6, cy + R * 0.62, Num(w.hi), R * 0.15, ink, 0, false, R * 0.6);
		}
		// the knob: skirt, grip, index line
		double r = R * 0.52;
		if (Has({"knob_skirt", "knob_cap", "knob_cap_shadow"})) { // (both into the knob's square; the cap turned from straight up)
			double rot = PI / 2 - ang(f);
			Spr("knob_skirt", cx - r, cy - r, 2 * r, 2 * r);
			SprRot("knob_cap_shadow", cx + ShX(), cy + ShY(), 2 * r, 2 * r, rot);
			SprRot("knob_cap", cx, cy, 2 * r, 2 * r, rot);
			(void)enabled;
			return;
		}
		Circle(cx, cy, r, C(30, 31, 33));
		Ring(cx, cy, r * 0.97, r * 0.06, C(70, 72, 76));
		Circle(cx, cy, r * 0.72, enabled ? C(46, 48, 51) : C(60, 60, 60));
		Arc(cx, cy, r * 0.62, 110 * PI / 180, 170 * PI / 180, r * 0.08, C(255, 255, 255, 40));
		double a = ang(f), ux = std::cos(a), uy = -std::sin(a);
		Stroke({P(cx + ux * r * 0.15, cy + uy * r * 0.15), P(cx + ux * r * 0.95, cy + uy * r * 0.95)}, r * 0.14, C(240, 240, 232));
	}

	void Lever (const Widget &w, double val, bool enabled)
	{
		DWORD ink = Ink();
		double lab = w.label.empty() ? 0 : std::min(15.0, 0.09 * w.h);
		Text(w.x + 0.5 * w.w, w.y + w.h - 0.5 * lab, w.label, lab * 0.85, ink, 0, true, w.w + 10);
		double cx = w.x + 0.5 * w.w, y0 = w.y + 0.08 * w.h, y1 = w.y + w.h - lab - 0.08 * w.h;
		double sw = std::max(5.0, 0.12 * w.w);
		const bool sp = Has({"lever_slot", "lever_handle"});
		if (sp) Slice9("lever_slot", cx - sw, y0 - sw, 2 * sw, y1 - y0 + 2 * sw);
		else {
			Round(cx - sw, y0 - sw, 2 * sw, y1 - y0 + 2 * sw, sw, C(BEZEL.r, BEZEL.g, BEZEL.b));
			Round(cx - sw * 0.45, y0 - sw * 0.45, sw * 0.9, y1 - y0 + sw * 0.9, sw * 0.45, C(6, 6, 6));
		}
		for (int i = 0; i <= 4; i++) {
			double y = y1 - (y1 - y0) * i / 4;
			Stroke({P(w.x + 2, y), P(cx - sw - 3, y)}, i % 2 ? 1.0 : 1.6, ink);
			Stroke({P(cx + sw + 3, y), P(w.x + w.w - 2, y)}, i % 2 ? 1.0 : 1.6, ink);
		}
		double f = std::isfinite(val) ? std::clamp(Frac(w, val), 0.0, 1.0) : 0;
		double hy = y1 - f * (y1 - y0), hw = 0.42 * w.w, hh = std::max(8.0, 0.06 * w.h);
		if (sp) { // (the handle's cell, 32 x 12 mm, across the lever's width)
			Spr("lever_handle", cx - hw, hy - hw * 12.0 / 32.0, 2 * hw, 2 * hw * 12.0 / 32.0);
			return;
		}
		Round(cx - hw, hy - hh / 2, 2 * hw, hh, hh * 0.4, enabled ? C(METAL.r, METAL.g, METAL.b) : C(150, 150, 150));
		RoundLine(cx - hw, hy - hh / 2, 2 * hw, hh, hh * 0.4, 1.0, C(METAL_DK.r, METAL_DK.g, METAL_DK.b));
		Rect(cx - hw + 3, hy - hh * 0.32, 2 * hw - 6, hh * 0.22, C(255, 255, 255, 110));
		Stroke({P(cx - hw + 2, hy), P(cx + hw - 2, hy)}, 1.0, C(60, 60, 60));
	}

	// ---- screens --------------------------------------------------------------

	// The MFD's parts in panel units: the screen, the button pitch
	struct MfdGeo { double sx, sy, side, bw, pitch, by, bh; };
	static MfdGeo Geo (const Widget &w)
	{
		double u = std::min(w.w, w.h / 0.92);
		MfdGeo g;
		g.bw = 0.14 * u;
		g.side = 0.72 * u;
		g.sx = w.x + 0.5 * w.w - 0.5 * g.side;
		g.sy = w.y + 0.05 * u;
		g.pitch = g.side / 6;
		g.by = g.sy + g.side + 0.025 * u;
		g.bh = 0.085 * u;
		return g;
	}
	void Mfd (const Widget &w, int slot)
	{
		MfdGeo g = Geo(w);
		double u = std::min(w.w, w.h / 0.92);
		const bool sp = Has({"mfd_bezel", "mfd_button"});
		if (sp) Spr("mfd_bezel", g.sx - g.bw, w.y, g.side + 2 * g.bw, 0.92 * u); // (its screen opening: 0.14 .. 0.86 u, 0.05 .. 0.77 u)
		else {
			Round(g.sx - g.bw, w.y, g.side + 2 * g.bw, std::min(w.h, 0.92 * u), 0.04 * u, C(40, 42, 45));
			RoundLine(g.sx - g.bw + 1, w.y + 1, g.side + 2 * g.bw - 2, std::min(w.h, 0.92 * u) - 2, 0.04 * u, 1.0, C(70, 72, 76));
			Rect(g.sx - 4, g.sy - 4, g.side + 8, g.side + 8, C(8, 8, 8));
		}
		DWORD capc = C(72, 74, 78), txt = C(228, 228, 220);
		for (int side = 0; side < 2; side++)
			for (int i = 0; i < 6; i++) {
				double cx = side ? g.sx + g.side + 0.5 * g.bw : g.sx - 0.5 * g.bw, cy = g.sy + (i + 0.5) * g.pitch;
				double cw = 0.78 * g.bw, ch = 0.56 * g.pitch;
				if (sp) Spr("mfd_button", cx - cw / 2, cy - ch / 2, cw, ch);
				else Round(cx - cw / 2, cy - ch / 2, cw, ch, 2, capc);
				const char *l = oapiMFDButtonLabel(slot, side * 6 + i);
				if (l) Text(cx, cy, l, std::min(0.42 * ch, 12.0), txt, 0, true, cw - 3);
			}
		static const char *bottom[3] = {"PWR", "SEL", "MNU"};
		for (int i = 0; i < 3; i++) {
			double cw = 0.2 * g.side, cx = g.sx + g.side * (0.2 + 0.3 * i);
			if (sp) Spr("mfd_button", cx - cw / 2, g.by, cw, g.bh);
			else Round(cx - cw / 2, g.by, cw, g.bh, 2, capc);
			Text(cx, g.by + 0.5 * g.bh, bottom[i], std::min(0.45 * g.bh, 12.0), txt, 0, true, cw - 3);
		}
	}

	// the attitude ball: pitch ladder and horizon, from the local horizon's
	// up direction in the vessel frame (n) and the pitch [deg]
	void Attitude (const Widget &w, VECTOR3 n, double pitch, double heading)
	{
		double R = 0.5 * std::min(w.w, w.h), cx = w.x + 0.5 * w.w, cy = w.y + 0.5 * w.h, ri = 0.84 * R;
		const bool sp = !pl.flat && Has({"adi_case", "adi_shade", "adi_glass", "adi_symbol", "adi_bank_pointer", "adi_bank_pointer_shadow"});
		if (pl.flat) Ring(cx, cy, ri + 1, 1.0, TC(T_LINE)); // (flat: no bezel)
		else if (!sp) {
			Circle(cx, cy, R, C(BEZEL.r, BEZEL.g, BEZEL.b));
			Ring(cx, cy, R * 0.95, R * 0.05, C(78, 80, 84));
		}
		// the sky's direction on the instrument (x right, y down)
		double ux = n.x, uy = -n.y, l = std::sqrt(ux * ux + uy * uy);
		if (l < 1e-6) { ux = 0; uy = -1; } else { ux /= l; uy /= l; }
		double kd = ri / 40.0; // pixels a degree
		auto clipLine = [&](double px, double py, double tx, double ty, double half, double r, double &a0, double &a1) {
			// the segment p + t*s, s in [-half, half], inside the circle of radius r
			double dx = px - cx, dy = py - cy;
			double b = dx * tx + dy * ty, c = dx * dx + dy * dy - r * r, d = b * b - c;
			if (d <= 0) return false;
			double sq = std::sqrt(d);
			a0 = std::max(-half, -b - sq); a1 = std::min(half, -b + sq);
			return a1 > a0;
		};
		// sky and ground: the circle cut by the horizon (Sutherland-Hodgman, one plane)
		std::vector<oapi::FVECTOR2> sky, ground;
		double off = -pitch * kd; // the horizon's distance from the centre, along the sky direction
		int N = 96;
		std::vector<std::pair<double, double>> ring(N);
		for (int i = 0; i < N; i++) { double a = 2 * PI * i / N; ring[i] = {cx + ri * std::cos(a), cy + ri * std::sin(a)}; }
		auto side = [&](const std::pair<double, double> &q) { return (q.first - cx) * ux + (q.second - cy) * uy - off; };
		for (int i = 0; i < N; i++) {
			auto a = ring[i], b2 = ring[(i + 1) % N];
			double sa = side(a), sb = side(b2);
			if (sa >= 0) sky.push_back(P(a.first, a.second)); else ground.push_back(P(a.first, a.second));
			if ((sa >= 0) != (sb >= 0)) {
				double t = sa / (sa - sb);
				oapi::FVECTOR2 q = P(a.first + t * (b2.first - a.first), a.second + t * (b2.second - a.second));
				sky.push_back(q); ground.push_back(q);
			}
		}
		Circle(cx, cy, ri, pl.flat ? C(24, 74, 112) : C(64, 126, 196));
		if (ground.size() >= 3) Fill(ground, pl.flat ? C(74, 52, 36) : C(124, 82, 46));
		// the horizon and the ladder
		double tx = -uy, ty = ux; // along the horizon
		DWORD white = pl.flat ? TC(T_TEXT) : C(244, 244, 238);
		for (int q = -90; q <= 90; q += 5) {
			double d = (q - pitch) * kd;
			if (std::fabs(d) > ri) continue;
			double px = cx + ux * d, py = cy + uy * d;
			double half = q == 0 ? ri : (q % 10 ? 0.14 * ri : 0.30 * ri), a0, a1;
			if (!clipLine(px, py, tx, ty, half, ri - 1, a0, a1)) continue;
			Stroke({P(px + tx * a0, py + ty * a0), P(px + tx * a1, py + ty * a1)}, q == 0 ? 2.0 : (pl.flat ? 1.0 : 1.3), white);
			if (q != 0 && q % 10 == 0 && std::fabs(d) < ri * 0.8)
				for (double sgn : {-1.0, 1.0}) {
					double e = sgn * (0.30 * ri + 12);
					double ex = px + tx * e, ey = py + ty * e;
					if ((ex - cx) * (ex - cx) + (ey - cy) * (ey - cy) < (ri - 8) * (ri - 8)) Text(ex, ey, std::to_string(std::abs(q)), 0.07 * R, white, 0, true);
				}
		}
		if (sp) { // the ball's shading, the case over its rim, the bank pointer turned the sky's way, the symbol, the glass
			double rot = std::atan2(ux, -uy);
			Spr("adi_shade", cx - R, cy - R, 2 * R, 2 * R);
			Spr("adi_case", cx - R, cy - R, 2 * R, 2 * R);
			SprRot("adi_bank_pointer_shadow", cx + ShX(), cy + ShY(), 2 * R, 2 * R, rot);
			SprRot("adi_bank_pointer", cx, cy, 2 * R, 2 * R, rot);
			Spr("adi_symbol", cx - R, cy - R, 2 * R, 2 * R);
			Spr("adi_glass", cx - R, cy - R, 2 * R, 2 * R);
		} else {
		// the bank pointer (on the rim, the sky's way) and the fixed marks
		double bx = cx + ux * ri, by = cy + uy * ri;
		Fill({P(bx, by), P(bx - ux * 10 + tx * 6, by - uy * 10 + ty * 6), P(bx - ux * 10 - tx * 6, by - uy * 10 - ty * 6)}, white);
		for (int deg : {-60, -45, -30, -20, -10, 0, 10, 20, 30, 45, 60}) {
			double a = (90 + deg) * PI / 180, ca = std::cos(a), sa = -std::sin(a);
			double r0 = deg % 30 == 0 ? R * 0.86 : R * 0.89;
			Stroke({P(cx + ca * r0, cy + sa * r0), P(cx + ca * R * 0.93, cy + sa * R * 0.93)}, deg == 0 ? 2.5 : 1.4, white);
		}
		DWORD yel = pl.flat ? TC(T_CAUTION) : C(255, 206, 40);
		Stroke({P(cx - ri * 0.45, cy), P(cx - ri * 0.16, cy), P(cx - ri * 0.08, cy + ri * 0.08)}, 3.0, yel);
		Stroke({P(cx + ri * 0.45, cy), P(cx + ri * 0.16, cy), P(cx + ri * 0.08, cy + ri * 0.08)}, 3.0, yel);
		Circle(cx, cy, 3, yel);
		}
		// the heading
		char hb[16];
		snprintf(hb, sizeof(hb), "%03.0f", std::fmod(heading + 360.0, 360.0));
		double hw = 0.26 * R, hh = 0.11 * R;
		Rect(cx - hw / 2, w.y + 0.02 * R, hw, hh, pl.flat ? TC(T_WINDOW) : C(8, 8, 8));
		if (pl.flat) RectLine(cx - hw / 2, w.y + 0.02 * R, hw, hh, 1.0, TC(T_ACCENT));
		Text(cx, w.y + 0.02 * R + hh / 2, hb, hh * 0.8, white, 0, true);
	}

	// =========================================================================
	// The flat set (the dark plate): the mission-control UI theme's look -
	// outline gauges, flat controls, thin lines, the theme's accent colours

	DWORD TC (const Rgb &c, int a = 255) const { return C(c, a); }
	void FText (double x, double y, const std::string &t, double h, const Rgb &c, int ha = 0, double maxW = 0, bool bold = false)
	{
		Text(x, y, t, h, TC(c), ha, bold, maxW);
	}
	const Rgb &FInk () const { return lit ? T_TEXT : T_DIM; }
	static const Rgb *FZoneAt (const Widget &w, double x)
	{
		if ((w.redBelow && x < *w.redBelow) || (w.redAbove && x > *w.redAbove)) return &T_WARN;
		if ((w.amberBelow && x < *w.amberBelow) || (w.amberAbove && x > *w.amberAbove)) return &T_CAUTION;
		return nullptr;
	}
	static Rgb FZone (const Zone &z) { return z.c.r == RED.r && z.c.g == RED.g ? T_WARN : T_CAUTION; }
	std::string Reading (const Widget &w, double v) const
	{
		char b[48];
		snprintf(b, sizeof(b), "%.*f", std::clamp(w.decimals, 0, 6), std::isfinite(v) ? v : 0.0);
		return b;
	}

	void FDial (const Widget &w, double val)
	{
		double R = 0.5 * std::min(w.w, w.h), cx = w.x + 0.5 * w.w, cy = w.y + 0.5 * w.h;
		auto ang = [](double f) { return (225.0 - 270.0 * f) * PI / 180.0; };
		double f = std::isfinite(val) ? std::clamp(Frac(w, val), -0.03, 1.03) : 0;
		const Rgb *z = FZoneAt(w, val);
		Arc(cx, cy, R * 0.80, ang(0), ang(1), R * 0.08, TC(T_RAISED));
		for (const Zone &zn : Zones(w)) if (zn.f1 > zn.f0) Arc(cx, cy, R * 0.93, ang(zn.f0), ang(zn.f1), R * 0.035, TC(FZone(zn)));
		if (f > 0.002) Arc(cx, cy, R * 0.80, ang(0), ang(std::min(f, 1.0)), R * 0.08, TC(z ? *z : T_ACCENT));
		int n = std::clamp(w.ticks, 1, 20);
		for (int i = 0; i <= n; i++) {
			double a = ang((double)i / n), ca = std::cos(a), sa = -std::sin(a);
			Stroke({P(cx + ca * R * 0.66, cy + sa * R * 0.66), P(cx + ca * R * 0.71, cy + sa * R * 0.71)}, 1.0, TC(T_FAINT));
		}
		// the value's mark across the arc (the needle's tip: the anchor at 0.84 R)
		double a = ang(f), ux = std::cos(a), uy = -std::sin(a);
		Stroke({P(cx + ux * R * 0.68, cy + uy * R * 0.68), P(cx + ux * R * 0.90, cy + uy * R * 0.90)}, R * 0.035, TC(T_TEXT));
		mono = true;
		FText(cx, cy - R * 0.04, Reading(w, val), R * 0.30, T_TEXT, 0, R * 1.0);
		mono = false;
		FText(cx, cy + R * 0.26, w.unit, R * 0.13, T_DIM, 0, R * 0.9);
		FText(cx, cy + R * 0.66, w.label, R * 0.15, FInk(), 0, R * 1.1, true);
		FText(cx - R * 0.62, cy + R * 0.86, Num(w.lo), R * 0.12, T_FAINT, 0, R * 0.5);
		FText(cx + R * 0.62, cy + R * 0.86, Num(w.hi), R * 0.12, T_FAINT, 0, R * 0.5);
	}

	void FTape (const Widget &w, double val)
	{
		double lab = w.label.empty() ? 0 : std::min(18.0, 0.10 * w.h);
		double x0 = w.x + 2, y0 = w.y + (w.unit.empty() ? 2 : 14), ww = w.w - 4, hh = w.h - lab - (y0 - w.y) - 2;
		Rect(x0, y0, ww, hh, TC(T_WINDOW));
		RectLine(x0, y0, ww, hh, 1.0, TC(T_LINE));
		FText(w.x + 0.5 * w.w, w.y + 6, w.unit, 10, T_DIM, 0, w.w - 4);
		double span = w.span > 0 ? w.span : (w.hi - w.lo) / 4;
		double k = hh / span, my = y0 + 0.5 * hh;
		double v = std::isfinite(val) ? std::clamp(val, w.lo, w.hi) : w.lo;
		for (const Zone &z : Zones(w)) {
			double a = w.lo + z.f0 * (w.hi - w.lo), b2 = w.lo + z.f1 * (w.hi - w.lo);
			double ya = std::clamp(my - (b2 - v) * k, y0, y0 + hh), yb = std::clamp(my - (a - v) * k, y0, y0 + hh);
			if (yb > ya) Rect(x0 + ww - 3, ya, 3, yb - ya, TC(FZone(z)));
		}
		double step = NiceStep(span, 8);
		double th = std::min(12.0, 0.22 * ww);
		for (double t = std::ceil((v - span / 2) / step) * step; t <= v + span / 2 + 1e-9; t += step) {
			if (t < w.lo - 1e-9 || t > w.hi + 1e-9) continue;
			double y = my - (t - v) * k;
			bool major = std::fmod(std::fabs(std::round(t / step)), 2.0) < 0.5;
			Stroke({P(x0 + 1, y), P(x0 + (major ? 0.2 : 0.11) * ww, y)}, 1.0, TC(major ? T_DIM : T_FAINT));
			if (major && y - th * 0.6 > y0 && y + th * 0.6 < y0 + hh && std::fabs(y - my) > th * 1.3)
				FText(x0 + 0.26 * ww, y, Num(t), th, T_DIM, -1, 0.6 * ww);
		}
		// the reading, boxed on the centre line
		double bh = std::min(20.0, 0.12 * hh);
		Rect(x0 + 1, my - bh / 2, ww - 2, bh, TC(T_PANEL));
		RectLine(x0 + 1, my - bh / 2, ww - 2, bh, 1.0, TC(T_ACCENT));
		mono = true;
		FText(x0 + ww / 2, my, Num(std::round(v * 10) / 10), bh * 0.7, T_TEXT, 0, ww - 6);
		mono = false;
		FText(w.x + 0.5 * w.w, w.y + w.h - 0.5 * lab, w.label, lab * 0.75, FInk(), 0, w.w, true);
	}

	void FBar (const Widget &w, double val)
	{
		bool vert = w.h >= w.w;
		double lab = w.label.empty() ? 0 : std::min(16.0, (vert ? 0.11 * w.h : 0.4 * w.h));
		double fx, fy, fw, fh;
		if (vert) { fw = std::min(0.32 * w.w, 14.0); fx = w.x + w.w - fw - 3; fy = w.y + 3; fh = w.h - lab - 6; }
		else { fh = std::min(0.32 * (w.h - lab), 12.0); fx = w.x + 3; fy = w.y + 3; fw = w.w - 6; }
		Round(fx, fy, fw, fh, std::min(fw, fh) * 0.3, TC(T_RAISED));
		double f = std::isfinite(val) ? std::clamp(Frac(w, val), 0.0, 1.0) : 0;
		const Rgb *z = FZoneAt(w, val);
		if (f > 0) {
			if (vert) Round(fx, fy + fh - f * fh, fw, f * fh, std::min(fw, f * fh) * 0.3, TC(z ? *z : T_ACCENT));
			else Round(fx, fy, f * fw, fh, std::min(fh, f * fw) * 0.3, TC(z ? *z : T_ACCENT));
		}
		for (const Zone &zn : Zones(w)) {
			if (vert) Rect(fx - 4, fy + fh - zn.f1 * fh, 1.5, (zn.f1 - zn.f0) * fh, TC(FZone(zn)));
			else Rect(fx + zn.f0 * fw, fy + fh + 3, (zn.f1 - zn.f0) * fw, 1.5, TC(FZone(zn)));
		}
		int n = std::clamp(w.ticks, 1, 20);
		for (int i = 0; i <= n; i++) {
			double t = (double)i / n;
			if (vert) {
				double y = fy + fh - t * fh;
				if (w.x < fx - 12 && (i == 0 || i == n || n <= 5)) FText(fx - 7, y, Num(w.lo + (w.hi - w.lo) * t), std::min(10.0, fh / (n + 1) * 0.9), T_FAINT, 1, fx - 8 - w.x);
			}
		}
		FText(w.x + 0.5 * w.w, w.y + w.h - 0.5 * lab, w.label, lab * 0.75, FInk(), 0, w.w, true);
	}

	void FNumber (const Widget &w, double val)
	{
		double lab = w.label.empty() ? 0 : std::min(16.0, 0.30 * w.h);
		FText(w.x + 2, w.y + 0.5 * lab, w.label, lab * 0.75, FInk(), -1, w.w - 4, true);
		double y0 = w.y + lab, h = w.h - lab;
		Round(w.x, y0, w.w, h, 4, TC(T_WINDOW));
		RoundLine(w.x, y0, w.w, h, 4, 1.0, TC(T_LINE));
		Rgb lc = ThemeLight(w.colour, T_TEXT);
		double uw = w.unit.empty() ? 0 : std::min(0.3 * w.w, TextW(w.unit, 0.32 * h, false) + 8);
		if (uw > 0) FText(w.x + w.w - 6, y0 + 0.5 * h, w.unit, 0.30 * h, T_DIM, 1, uw);
		mono = true;
		FText(w.x + w.w - 8 - uw, y0 + 0.5 * h, Reading(w, val), 0.56 * h, lc, 1, w.w - 14 - uw);
		mono = false;
	}

	void FLampFace (double x, double y, double w, double h, const std::string &text, const std::string &colour, bool on)
	{
		Rgb lc = ThemeLight(colour, T_CAUTION);
		if (on) {
			Round(x + 1, y + 1, w - 2, h - 2, 4, TC(lc, 46));
			RoundLine(x + 1, y + 1, w - 2, h - 2, 4, 1.4, TC(lc));
			FText(x + 0.5 * w, y + 0.5 * h, text, std::min(0.34 * h, 13.0), lc, 0, w - 10, true);
		} else {
			RoundLine(x + 1, y + 1, w - 2, h - 2, 4, 1.0, TC(T_LINE));
			FText(x + 0.5 * w, y + 0.5 * h, text, std::min(0.34 * h, 13.0), T_FAINT, 0, w - 10, true);
		}
	}
	void FWarnings (const Widget &w, const std::vector<bool> &on)
	{
		int cols = w.columns > 0 ? w.columns : 4;
		int rows = std::max(1, ((int)w.cells.size() + cols - 1) / cols);
		double cw = (w.w - 8) / cols, ch = (w.h - 8) / rows;
		for (size_t i = 0; i < w.cells.size(); i++) {
			int r = (int)i / cols, c = (int)i % cols;
			FLampFace(w.x + 4 + c * cw + 1, w.y + 4 + r * ch + 1, cw - 2, ch - 2, w.cells[i].label, w.cells[i].colour, i < on.size() && on[i]);
		}
	}

	// a flat toggle: a pill track with its thumb at the position; tinted while on
	void FToggle (const Widget &w, int pos, int n, bool guarded, bool coverOpen, bool enabled, bool on)
	{
		ToggleGeo g = TGeo(w, n, guarded);
		FText(w.x + 0.5 * w.w, w.y + 0.55 * g.th, w.label, g.th * 0.9, FInk(), 0, w.w, true);
		std::vector<std::string> names = Names(w, n);
		FText(g.cx, g.top - 0.65 * g.ph, names.front(), g.ph, pos == 0 ? T_TEXT : T_FAINT, 0, w.w);
		FText(g.cx, g.bot + 0.65 * g.ph, names.back(), g.ph, pos == n - 1 ? T_TEXT : T_FAINT, 0, w.w);
		double tw = std::max(8.0, g.r * 1.1), y0 = g.top + 2, y1 = g.bot - 2;
		if (n == 3 && names.size() == 3) FText(g.cx + tw * 0.5 + 4, g.cy, names[1], g.ph, pos == 1 ? T_TEXT : T_FAINT, -1, w.x + w.w - g.cx - tw * 0.5 - 4);
		Round(g.cx - tw / 2, y0, tw, y1 - y0, tw / 2, TC(on ? T_ACCENT : T_RAISED, on ? 90 : 255));
		RoundLine(g.cx - tw / 2, y0, tw, y1 - y0, tw / 2, 1.0, TC(on ? T_ACCENT : T_LINE));
		double tr = tw / 2 - 2.5;
		double ty = n == 3 && pos == 1 ? g.cy : pos == 0 ? y0 + tw / 2 : y1 - tw / 2;
		Circle(g.cx, ty, tr, TC(enabled ? T_TEXT : T_FAINT));
		if (guarded) {
			double gx = g.cx - tw / 2 - 6, gw = tw + 12;
			if (coverOpen) Rect(gx, g.top - g.ph * 1.2 - 0.07 * w.h, gw, 2.5, TC(T_WARN));
			else { // the guard: hatched over the track
				Round(gx, y0 - 3, gw, y1 - y0 + 6, 4, TC(T_PANEL, 200));
				RoundLine(gx, y0 - 3, gw, y1 - y0 + 6, 4, 1.4, TC(T_WARN));
				for (double yy = y0 + 4; yy < y1 - 4; yy += 8) Stroke({P(gx + 3, yy + 6), P(gx + gw - 3, yy)}, 1.0, TC(T_WARN, 150));
			}
		}
	}

	void FButton (const Widget &w, bool lit, bool pressed, bool enabled)
	{
		const std::string st = w.style.empty() ? "grey" : w.style;
		Rgb c = st == "red" ? T_WARN : st == "green" ? T_OK : st == "amber" ? T_CAUTION : st == "blue" ? T_ACCENT : T_DIM;
		if (!w.colour.empty()) c = ThemeLight(w.colour, c);
		double in = 3;
		Round(w.x + in, w.y + in, w.w - 2 * in, w.h - 2 * in, 6, TC(pressed ? c : T_RAISED, pressed ? 110 : 255));
		if (lit) Round(w.x + in, w.y + in, w.w - 2 * in, w.h - 2 * in, 6, TC(c, 60));
		RoundLine(w.x + in, w.y + in, w.w - 2 * in, w.h - 2 * in, 6, lit ? 1.6 : 1.0, TC(enabled ? c : T_FAINT, lit ? 255 : 150));
		FText(w.x + 0.5 * w.w, w.y + 0.5 * w.h, w.label, std::min(0.2 * w.h, 13.0), lit ? c : (enabled ? T_TEXT : T_FAINT), 0, w.w - 2 * in - 8, true);
	}

	void FKnob (const Widget &w, double val, bool enabled)
	{
		double lab = w.label.empty() ? 0 : std::min(15.0, 0.14 * w.h);
		double R = 0.5 * std::min(w.w, w.h - lab), cx = w.x + 0.5 * w.w, cy = w.y + 0.5 * (w.h - lab) + 2;
		FText(cx, w.y + w.h - 0.5 * lab, w.label, lab * 0.8, FInk(), 0, w.w, true);
		size_t n = w.values.size();
		auto ang = [&](double f) {
			double sweep = n >= 2 ? std::min(270.0, (n - 1) * 45.0) : 270.0;
			return (90 + sweep / 2 - sweep * f) * PI / 180;
		};
		double f;
		size_t sel = 0;
		if (n >= 2) {
			for (size_t i = 1; i < n; i++) if (std::fabs(w.values[i] - val) < std::fabs(w.values[sel] - val)) sel = i;
			f = (double)sel / (n - 1);
			for (size_t i = 0; i < n; i++) {
				double a = ang((double)i / (n - 1)), ca = std::cos(a), sa = -std::sin(a);
				std::string t = i < w.labels.size() ? w.labels[i] : Num(w.values[i]);
				FText(cx + ca * R * 0.84, cy + sa * R * 0.84, t, R * 0.17, i == sel ? T_ACCENT : T_FAINT, std::fabs(ca) < 0.3 ? 0 : (ca < 0 ? 1 : -1), R * 0.9, i == sel);
			}
		} else {
			f = std::isfinite(val) ? std::clamp(Frac(w, val), 0.0, 1.0) : 0;
			Arc(cx, cy, R * 0.66, ang(0), ang(1), R * 0.05, TC(T_RAISED));
			if (f > 0.002) Arc(cx, cy, R * 0.66, ang(0), ang(f), R * 0.05, TC(T_ACCENT));
		}
		double r = R * 0.48;
		Circle(cx, cy, r, TC(T_RAISED));
		Ring(cx, cy, r, 1.0, TC(T_LINE));
		double a = ang(f), ux = std::cos(a), uy = -std::sin(a);
		Stroke({P(cx + ux * r * 0.35, cy + uy * r * 0.35), P(cx + ux * r * 0.9, cy + uy * r * 0.9)}, std::max(1.5, r * 0.1), TC(enabled ? T_ACCENT : T_FAINT));
	}

	void FLever (const Widget &w, double val, bool enabled)
	{
		double lab = w.label.empty() ? 0 : std::min(15.0, 0.09 * w.h);
		FText(w.x + 0.5 * w.w, w.y + w.h - 0.5 * lab, w.label, lab * 0.8, FInk(), 0, w.w, true);
		double cx = w.x + 0.5 * w.w, y0 = w.y + 0.08 * w.h, y1 = w.y + w.h - lab - 0.08 * w.h;
		double sw = 3;
		Round(cx - sw, y0, 2 * sw, y1 - y0, sw, TC(T_RAISED));
		double f = std::isfinite(val) ? std::clamp(Frac(w, val), 0.0, 1.0) : 0;
		double hy = y1 - f * (y1 - y0);
		if (f > 0) Round(cx - sw, hy, 2 * sw, y1 - hy, sw, TC(T_ACCENT));
		for (int i = 0; i <= 4; i++) {
			double y = y1 - (y1 - y0) * i / 4;
			Stroke({P(w.x + 4, y), P(cx - sw - 5, y)}, 1.0, TC(T_FAINT));
		}
		double hw = 0.36 * w.w, hh = std::max(7.0, 0.045 * w.h);
		Round(cx - hw, hy - hh / 2, 2 * hw, hh, hh / 2, TC(enabled ? T_TEXT : T_FAINT));
		mono = true;
		FText(w.x + w.w - 2, y0 - 0.04 * w.h, Num(std::round(f * 100)) + "%", std::min(10.0, 0.05 * w.h), T_DIM, 1, w.w);
		mono = false;
	}

	void FMfd (const Widget &w, int slot)
	{
		MfdGeo g = Geo(w);
		double u = std::min(w.w, w.h / 0.92);
		Round(g.sx - g.bw, w.y, g.side + 2 * g.bw, std::min(w.h, 0.92 * u), 6, TC(T_WINDOW));
		RoundLine(g.sx - g.bw, w.y, g.side + 2 * g.bw, std::min(w.h, 0.92 * u), 6, 1.0, TC(T_LINE));
		Rect(g.sx - 2, g.sy - 2, g.side + 4, g.side + 4, C(0, 0, 0));
		for (int side = 0; side < 2; side++)
			for (int i = 0; i < 6; i++) {
				double cx = side ? g.sx + g.side + 0.5 * g.bw : g.sx - 0.5 * g.bw, cy = g.sy + (i + 0.5) * g.pitch;
				double cw = 0.78 * g.bw, ch = 0.56 * g.pitch;
				const char *l = oapiMFDButtonLabel(slot, side * 6 + i);
				RoundLine(cx - cw / 2, cy - ch / 2, cw, ch, 3, 1.0, TC(l ? T_LINE : T_RAISED));
				if (l) FText(cx, cy, l, std::min(0.42 * ch, 12.0), T_TEXT, 0, cw - 3, true);
			}
		static const char *bottom[3] = {"PWR", "SEL", "MNU"};
		for (int i = 0; i < 3; i++) {
			double cw = 0.2 * g.side, cx = g.sx + g.side * (0.2 + 0.3 * i);
			RoundLine(cx - cw / 2, g.by, cw, g.bh, 3, 1.0, TC(T_LINE));
			FText(cx, g.by + 0.5 * g.bh, bottom[i], std::min(0.45 * g.bh, 12.0), T_DIM, 0, cw - 3, true);
		}
	}

	// ---- plate marks ------------------------------------------------------------

	void Label (const Widget &w)
	{
		Text(w.x, w.y + 0.5 * w.h, w.text.empty() ? w.label : w.text, w.h, pl.flat ? TC(FInk()) : Ink(), -1, !pl.flat);
	}
	void Frame (const Widget &w)
	{
		DWORD ink = pl.flat ? TC(T_LINE) : Ink();
		double th = 13;
		if (pl.flat) { // a hairline and a dim caption
			RoundLine(w.x + 1, w.y + th * 0.5, w.w - 2, w.h - th * 0.5 - 1, 6, 1.0, ink);
			if (!w.label.empty()) {
				double tw = TextW(w.label, th * 0.85, true);
				Rect(w.x + 12, w.y, tw + 10, th, TC(T_PANEL));
				FText(w.x + 17, w.y + th * 0.5, w.label, th * 0.85, FInk(), -1, 0, true);
			}
			return;
		}
		if (atlas && atlas->Extra("subpanel")) { // [subpanel] a plate let into the main one, in place of the outline
			// its top edge under the caption's line; a tone of its own; its edge with a fastener in each corner;
			// more fasteners along an edge about every 60 mm
			const double fy = w.y + th, fh = w.h - th;
			const uint32_t s0 = seed;
			const SpriteAtlas::Sprite *sub = atlas->Extra("subpanel");
			const double mg = PxU(sub->slice[0]);
			if (atlas->Extra("subpanel_tone")) Spr("subpanel_tone", w.x + 0.3 * mg, fy + 0.3 * mg, w.w - 0.6 * mg, fh - 0.6 * mg);
			Slice9("subpanel", w.x, fy, w.w, fh);
			int nf = 0;
			if (const SpriteAtlas::Sprite *fs = atlas->Extra("plate_fastener")) {
				const double fd = PxU(atlas->W(*fs)), in = 0.58 * mg, pitch = 60.0 / mmu; // (the corner fasteners sit 0.58 of the margin in)
				for (int horiz = 0; horiz < 2; horiz++) {
					const double len = (horiz ? w.w : fh) - 2 * in;
					const int n = (int)std::floor(len / pitch + 0.5) - 1; // between the corners
					for (int i = 1; i <= n; i++)
						for (int far = 0; far < 2; far++) {
							const double t = in + len * i / (n + 1);
							const double cx = horiz ? w.x + t : (far ? w.x + w.w - in : w.x + in), cy = horiz ? (far ? fy + fh - in : fy + in) : fy + t;
							seed = s0 + (uint32_t)(i * 31 + far * 17 + horiz * 5);
							Spr("plate_fastener", cx - fd / 2, cy - fd / 2, fd, fd);
							nf++;
						}
				}
			}
			seed = s0;
			static bool said = false;
			if (!said) { said = true; LOGOUT("Panels: frames drawn as sub-panels (the first: %d fasteners along its edges)", nf); }
			if (!w.label.empty()) Text(w.x + 0.3 * mg + 4, w.y + th * 0.5, w.label, th, ink, -1, true); // (painted on the main plate, over the sub-panel's edge)
			return;
		}
		RoundLine(w.x + 1, w.y + th * 0.5, w.w - 2, w.h - th * 0.5 - 1, 6, 1.4, ink);
		if (!w.label.empty()) {
			double tw = TextW(w.label, th);
			Rect(w.x + 12, w.y, tw + 10, th, C(pl.plate.r, pl.plate.g, pl.plate.b));
			Text(w.x + 17, w.y + th * 0.5, w.label, th, ink, -1, true);
		}
	}
};

void DrawWidget (PanelPainter &d, const Widget &w, const Reading &r);

// =======================================================================
// [cockpit] The editor's bench: a panel drawn whole into a surface

PanelCanvas::PanelCanvas () {}

PanelCanvas::~PanelCanvas ()
{
	for (auto &f : fonts) if (f.second) oapiReleaseFont(f.second);
}

// [relight] the cockpit's light on a panel (ART-SPEC v2, 5): the panel's frame is the vessel's with z
// reversed (the panel faces the pilot: its +z is the vessel's -z)
namespace {
	oapi::SpriteLight CockpitLight (VESSEL4 *v, bool flood)
	{
		oapi::SpriteLight l{};
		l.up[1] = 1.0f;
		l.sun[2] = 1.0f;
		l.cabin = flood ? 0.15f : 0.05f; // (ART-SPEC v2, 5: + 0.10 x the sun's irradiance, bounced in the cabin)
		l.emissive = 1.0f;
		if (flood) l.flood[0] = 0.60f, l.flood[1] = 0.552f, l.flood[2] = 0.468f; // (warm white x 0.6)
		if (!v) return l;
		MATRIX3 R;
		v->GetRotationMatrix(R);
		VECTOR3 pv;
		v->GetGlobalPos(pv);
		auto toPanel = [&](const VECTOR3 &g, float out[3]) { // (a global direction into the panel's frame)
			VECTOR3 loc = tmul(R, g);
			double n = length(loc);
			if (n <= 0) return;
			out[0] = (float)(loc.x / n), out[1] = (float)(loc.y / n), out[2] = (float)(-loc.z / n);
		};
		// the sun: its direction, its irradiance (1 at 1 AU), hidden behind the planet
		OBJHANDLE hSun = oapiGetGbodyByIndex(0), hRef = v->GetSurfaceRef();
		VECTOR3 ps{0, 0, 0}, pp{0, 0, 0};
		if (hSun) oapiGetGlobalPos(hSun, &ps);
		VECTOR3 ds = ps - pv;
		double dsun = length(ds);
		double E = dsun > 0 ? std::pow(1.495978707e11 / dsun, 2.0) : 0.0;
		double R0 = 0, rv = 0, sunElev = 1, rho = 0;
		VECTOR3 up{0, 1, 0};
		if (hRef) {
			oapiGetGlobalPos(hRef, &pp);
			R0 = oapiGetSize(hRef);
			VECTOR3 rel = pv - pp;
			rv = length(rel);
			if (rv > 0) up = rel / rv;
			VECTOR3 dn = ds / std::max(dsun, 1.0);
			double t = dotp(pp - pv, dn);
			if (t > 0 && rv > 0 && dotp(pp - pv, pp - pv) - t * t < R0 * R0) E = 0.0; // (in the planet's shadow)
			sunElev = dotp(dn, up);
			rho = v->GetAtmDensity();
		}
		toPanel(ds, l.sun);
		l.sunE = (float)E;
		l.cabin += (float)(0.10 * std::min(E, 2.0)); // (the sunlit cabin's light, bounced: also on a panel the sun misses)
		toPanel(up, l.up);
		// the sky (daylight in the air) and the ground's light from below
		double air = std::clamp(rho / 1.225, 0.0, 1.0);
		double day = std::clamp(sunElev * 4.0 + 0.3, 0.0, 1.0) * std::min(1.0, E);
		const double SKY[3] = {0.20, 0.26, 0.36};
		double frac = rv > R0 && R0 > 0 ? 1.0 - std::sqrt(std::max(0.0, 1.0 - (R0 / rv) * (R0 / rv))) : 0.0; // (the planet's share of the sky below)
		double g = 0.3 * E * std::max(0.0, sunElev) * frac;
		for (int i = 0; i < 3; i++) l.sky[i] = (float)(SKY[i] * air * day), l.ground[i] = (float)g;
		return l;
	}
	// (has the light changed enough to draw the panel again? 2 deg, 5 %)
	bool LightMoved (const oapi::SpriteLight &a, const oapi::SpriteLight &b)
	{
		auto dot = [](const float x[3], const float y[3]) { return x[0] * y[0] + x[1] * y[1] + x[2] * y[2]; };
		auto near = [](double x, double y) { return std::fabs(x - y) <= 0.05 * std::max(std::fabs(x), std::fabs(y)) + 0.005; };
		if (dot(a.sun, b.sun) < 0.99939 || dot(a.up, b.up) < 0.99939) return true;
		if (!near(a.sunE, b.sunE) || !near(a.cabin, b.cabin)) return true;
		for (int i = 0; i < 3; i++) if (!near(a.sky[i], b.sky[i]) || !near(a.ground[i], b.ground[i]) || !near(a.flood[i], b.flood[i])) return true;
		return false;
	}
}

void PanelCanvas::Draw (SURFHANDLE surf, double s, const vdef::cockpit::Panel &p,
	const std::function<Reading (const Widget &)> &read, bool lit, bool night)
{
	if (!surf || !(p.w > 0 && p.h > 0)) return;
	if (p.style != "dark" && !atlas) {
		atlas = std::make_unique<SpriteAtlas>();
		atlas->Load();
	}
	oapi::Sketchpad *skp = oapiGetSketchpad(surf);
	if (!skp) return;
	PanelPainter d{skp, s, &fonts, PlateOf(p.style), lit, false};
	d.mmu = p.mmPerUnit;
	if (!d.pl.flat) d.atlas = atlas.get();
	if (!d.pl.flat) { // [relight] (a preview: the sun from the upper left in front, a daylight sky)
		oapi::SpriteLight l = CockpitLight(nullptr, lit);
		l.sun[0] = -0.45f, l.sun[1] = 0.55f, l.sun[2] = 0.70f, l.sunE = night ? 0.0f : 0.9f;
		for (int i = 0; i < 3; i++) l.sky[i] = night ? 0.0f : 0.25f, l.ground[i] = night ? 0.0f : 0.08f;
		l.cabin += 0.10f * l.sunE;
		d.SetLight(&l);
	}
	d.PlateAll(p);
	for (const Widget &w : p.widgets) if (w.type == "frame") d.Frame(w);
	for (const Widget &w : p.widgets) if (w.type == "label") d.Label(w);
	std::vector<Reading> rd;
	for (const Widget &w : p.widgets) {
		Reading r;
		if (w.type != "label" && w.type != "frame") r = read(w);
		r.preview = true;
		rd.push_back(r);
		if (w.type == "label" || w.type == "frame") continue;
		d.seed = Fnv(p.id + "/" + w.id); // [relight] (its sprites' variants)
		DrawWidget(d, w, r);
	}
	if (night) { // the panel in the dark: what lights itself shows (backlit legends, lit lamps, readouts)
		d.Rect(0, 0, p.w, p.h, C(0, 2, 6, 205));
		for (const Widget &w : p.widgets) if (w.type == "frame") d.Frame(w);
		for (const Widget &w : p.widgets) if (w.type == "label") d.Label(w);
		for (size_t k = 0; k < p.widgets.size(); k++) {
			const Widget &w = p.widgets[k];
			if ((w.type == "lamp" && rd[k].when) || w.type == "number" || w.type == "warnings") DrawWidget(d, w, rd[k]);
		}
	}
	oapiReleaseSketchpad(skp);
}

// =======================================================================
// The panels

Panels::Panels (VESSEL4 *_v, const VesselDef &_def, Behaviour *_b, const Vec3 &_cg)
: v(_v), def(_def), b(_b), cg(_cg)
{
	vdef::cockpit::Read(def, ck);
	ps.resize(ck.panels.size());
	for (size_t i = 0; i < ck.panels.size(); i++) {
		PState &p = ps[i];
		p.p = &ck.panels[i];
		std::string pp = "cockpit/panels/" + p.p->id;
		if (!p.p->backlight.empty()) p.backlight = b->Watch(p.p->backlight, pp + "/backlight");
		p.ws.resize(p.p->widgets.size());
		for (size_t k = 0; k < p.p->widgets.size(); k++) {
			const Widget &w = p.p->widgets[k];
			WState &st = p.ws[k];
			std::string wp = pp + "/widgets/" + w.id;
			auto watch = [&](const std::string &e, const char *key) { return e.empty() ? -1 : b->Watch(e, wp + "/" + key); };
			st.value = watch(w.value, "value");
			st.when = watch(w.when, "when");
			st.lit = watch(w.lit, "lit");
			st.enabled = watch(w.enabledWhen, "enabledWhen");
			if (w.IsControl()) st.shows = watch(Shows(def, w), "shows");
			for (size_t c = 0; c < w.cells.size(); c++) st.cells.push_back(watch(w.cells[c].when, "cells"));
		}
	}
}

Panels::~Panels ()
{
	for (PState &p : ps) {
		if (p.tex) oapiDestroySurface(p.tex);
		if (p.mesh) oapiDeleteMesh(p.mesh);
	}
	for (auto &f : fonts) if (f.second) oapiReleaseFont(f.second);
}

bool Panels::ApplyFirstView ()
{
	if (ck.views.empty()) return false;
	Vec3 pos, dir;
	Place(def, ck.views[0], pos, dir);
	if (ck.views[0].hasPos || !ck.views[0].part.empty()) v->SetCameraOffset(_V(pos[0] - cg[0], pos[1] - cg[1], pos[2] - cg[2]));
	if (ck.views[0].hasDir) {
		double n = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
		if (n > 0) v->SetCameraDefaultDirection(_V(dir[0] / n, dir[1] / n, dir[2] / n));
	}
	return true;
}

double Panels::Val (int watch) const { return watch >= 0 ? b->WatchValue(watch) : 0.0; }
bool Panels::Enabled (const WState &st) const { return st.enabled < 0 || Val(st.enabled) != 0.0; }

void Panels::Build (PState &p, DWORD viewW)
{
	const vdef::cockpit::Panel &pn = *p.p;
	if (pn.style != "dark" && !atlas) { // the classic set's sprites, once
		atlas = std::make_unique<SpriteAtlas>();
		atlas->Load();
	}
	double s = std::clamp((double)viewW / pn.w, 1.0, 2.0);
	s = std::min(s, 4096.0 / std::max(pn.w, pn.h));
	int tw = std::max(1, (int)std::lround(pn.w * s)), th = std::max(1, (int)std::lround(pn.h * s));
	p.s = s;
	p.tex = oapiCreateSurfaceEx(tw, th, OAPISURFACE_RENDERTARGET | OAPISURFACE_TEXTURE | OAPISURFACE_SKETCHPAD | OAPISURFACE_NOMIPMAPS);
	// the billboard: the plate, then a group per MFD screen
	std::vector<MESHGROUP> grp;
	std::vector<std::vector<NTVERTEX>> vtx;
	static WORD idx[6] = {0, 1, 2, 3, 2, 1};
	auto quad = [&](double x0, double y0, double x1, double y1, float u0, float v0, float u1, float v1) {
		vtx.push_back(std::vector<NTVERTEX>(4));
		NTVERTEX *q = vtx.back().data();
		auto set = [](NTVERTEX &n, double x, double y, float u, float vv) { memset(&n, 0, sizeof(n)); n.x = (float)x; n.y = (float)y; n.z = 0; n.tu = u; n.tv = vv; };
		set(q[0], x0, y0, u0, v0); set(q[1], x1, y0, u1, v0); set(q[2], x0, y1, u0, v1); set(q[3], x1, y1, u1, v1);
	};
	quad(0, 0, pn.w, pn.h, 0, 0, 1, 1);
	std::vector<int> mfdWidget;
	for (size_t k = 0; k < pn.widgets.size(); k++)
		if (pn.widgets[k].type == "mfd" && MfdSlot(pn.widgets[k].slot) >= 0) {
			PanelPainter::MfdGeo g = PanelPainter::Geo(pn.widgets[k]);
			quad(g.sx, g.sy, g.sx + g.side, g.sy + g.side, 0, 0, 1, 1);
			mfdWidget.push_back((int)k);
		}
	for (auto &q : vtx) {
		MESHGROUP m;
		memset(&m, 0, sizeof(m));
		m.Vtx = q.data(); m.nVtx = 4; m.Idx = idx; m.nIdx = 6; m.TexIdx = 0;
		grp.push_back(m);
	}
	p.mesh = oapiCreateMesh((DWORD)grp.size(), grp.data());
	p.lit = -1;
}

bool Panels::Load (int id, PANELHANDLE hPanel, DWORD viewW, DWORD viewH)
{
	if (id < 0 || id >= (int)ps.size()) return false;
	PState &p = ps[id];
	const vdef::cockpit::Panel &pn = *p.p;
	if (!(pn.w > 0 && pn.h > 0)) return false;
	if (!p.tex) Build(p, viewW);
	if (!p.tex || !p.mesh) return false;
	cur = id;
	const bool above = !pn.above.empty();
	v->SetPanelBackground(hPanel, &p.tex, 1, p.mesh, (DWORD)std::lround(pn.w), (DWORD)std::lround(pn.h), 0,
		above ? PANEL_ATTACH_TOP | PANEL_MOVEOUT_TOP : PANEL_ATTACH_BOTTOM | PANEL_MOVEOUT_BOTTOM);
	double defscale = (double)viewW / pn.w;
	v->SetPanelScaling(hPanel, defscale, std::max(defscale, 1.0));
	// the MFD screens (mesh groups 1..) and the mouse areas
	int g = 1;
	areas.clear();
	for (size_t k = 0; k < pn.widgets.size(); k++) {
		const Widget &w = pn.widgets[k];
		auto rect = [](double x, double y, double ww, double hh) {
			RECT r; r.left = (LONG)std::floor(x); r.top = (LONG)std::floor(y); r.right = (LONG)std::ceil(x + ww); r.bottom = (LONG)std::ceil(y + hh); return r;
		};
		if (w.type == "mfd") {
			int slot = MfdSlot(w.slot);
			if (slot < 0) continue;
			v->RegisterPanelMFDGeometry(hPanel, slot, 0, g++);
			PanelPainter::MfdGeo geo = PanelPainter::Geo(w);
			for (int part = 1; part <= 3; part++) {
				areas.push_back({(int)k, part});
				RECT r = part == 1 ? rect(geo.sx - geo.bw, geo.sy, geo.bw, geo.side)
				       : part == 2 ? rect(geo.sx + geo.side, geo.sy, geo.bw, geo.side)
				       : rect(geo.sx, geo.by, geo.side, geo.bh);
				v->RegisterPanelArea(hPanel, 1 + (int)areas.size(), r, PANEL_REDRAW_NEVER,
					part == 3 ? PANEL_MOUSE_LBDOWN : PANEL_MOUSE_LBDOWN | PANEL_MOUSE_LBPRESSED | PANEL_MOUSE_LBUP, NULL, &areas.back());
			}
			continue;
		}
		if (!w.IsControl()) continue;
		int mouse = PANEL_MOUSE_LBDOWN;
		if (w.type == "lever") mouse |= PANEL_MOUSE_LBPRESSED;
		if (w.type == "button") mouse |= PANEL_MOUSE_LBUP;
		if (w.type == "guarded") mouse |= PANEL_MOUSE_RBDOWN;
		areas.push_back({(int)k, 0});
		v->RegisterPanelArea(hPanel, 1 + (int)areas.size(), rect(w.x, w.y, w.w, w.h), PANEL_REDRAW_NEVER, mouse, NULL, &areas.back());
	}
	// the redraw area, last (a click finds the controls' areas first)
	RECT none = {0, 0, 0, 0};
	v->RegisterPanelArea(hPanel, 1, none, PANEL_REDRAW_ALWAYS, PANEL_MOUSE_IGNORE, p.tex, nullptr);
	// neighbours: the panels below the view in a row, those above it in a row over them
	std::vector<int> below, overhead;
	for (size_t i = 0; i < ps.size(); i++) (ps[i].p->above.empty() ? below : overhead).push_back((int)i);
	auto at = [](const std::vector<int> &l, int i) { return i >= 0 && i < (int)l.size() ? l[i] : -1; };
	const std::vector<int> &row = above ? overhead : below;
	int j = (int)(std::find(row.begin(), row.end(), id) - row.begin());
	int up = above ? -1 : (overhead.empty() ? -1 : at(overhead, std::min(j, (int)overhead.size() - 1)));
	int down = above ? (below.empty() ? -1 : at(below, std::min(j, (int)below.size() - 1))) : -1;
	oapiSetPanelNeighbours(at(row, j - 1), at(row, j + 1), up, down);
	// the view it is shown with
	const View *vw = ck.FindView(above ? pn.above : pn.below);
	if (!vw && !ck.views.empty()) vw = &ck.views[0];
	if (vw) {
		Vec3 pos, dir;
		Place(def, *vw, pos, dir);
		if (vw->hasPos || !vw->part.empty()) v->SetCameraOffset(_V(pos[0] - cg[0], pos[1] - cg[1], pos[2] - cg[2]));
		double n = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
		if (n > 0) v->SetCameraDefaultDirection(_V(dir[0] / n, dir[1] / n, dir[2] / n));
	}
	oapiCameraSetCockpitDir(0, above ? 20 * RAD : 0);
	for (WState &st : p.ws) st.sig.clear();
	p.lit = -1;
	return true;
}

// ---- controls ---------------------------------------------------------------

// ---- controls (shared with the editor's bench: CockpitUI) ---------------------

int SwitchPositions (const Widget &w) { return w.type == "guarded" ? 2 : std::clamp(w.positions, 2, 3); }

double PositionValue (const Widget &w, int pos, int n)
{
	if ((int)w.values.size() == n) return w.values[pos];
	double top = n - 1 - pos; // (top: the highest)
	if (n == 2 && w.invert) top = pos;
	return top;
}

int SwitchPosition (const Widget &w, const Reading &r)
{
	int n = SwitchPositions(w);
	if (!r.hasShows) return n - 1;
	double x = r.value;
	if (!w.action.empty() && n == 2 && w.values.empty()) { // (on: up, unless inverted)
		bool on = x >= 0.5;
		return (on != w.invert) ? 0 : 1;
	}
	int best = 0;
	for (int i = 1; i < n; i++) if (std::fabs(PositionValue(w, i, n) - x) < std::fabs(PositionValue(w, best, n) - x)) best = i;
	return best;
}

bool ControlClick (const Widget &w, int event, double mx, double my, Reading &r, Click &c)
{
	c = Click();
	if (!r.enabled) return false;
	auto act = [&]() { c.action = w.action; };
	auto set = [&](double v) { c.channel = w.sets; c.value = v; };
	if (w.type == "switch" || w.type == "guarded") {
		int n = SwitchPositions(w), pos = SwitchPosition(w, r);
		if (w.type == "guarded") {
			if (event & PANEL_MOUSE_RBDOWN) { // close the cover: it pushes the switch to its bottom position
				if (!r.cover) return false;
				r.cover = false;
				if (pos != 1) { if (!w.action.empty()) act(); else set(PositionValue(w, 1, n)); }
				return true;
			}
			if (!(event & PANEL_MOUSE_LBDOWN)) return false;
			if (!r.cover) { r.cover = true; return true; }
		}
		if (!(event & PANEL_MOUSE_LBDOWN)) return false;
		bool upper = my < 0.5 * w.h;
		int want = std::clamp(pos + (upper ? -1 : 1), 0, n - 1);
		if (want == pos) return false;
		if (!w.action.empty()) act();
		else set(PositionValue(w, want, n));
		return true;
	}
	if (w.type == "button") {
		if (event & PANEL_MOUSE_LBDOWN) {
			r.pressed = true;
			if (!w.action.empty()) act();
			else set(w.values.empty() ? 1.0 : w.values[0]);
		} else if (event & PANEL_MOUSE_LBUP) r.pressed = false;
		return true;
	}
	if (w.type == "knob") {
		if (!(event & PANEL_MOUSE_LBDOWN)) return false;
		bool next = mx >= 0.5 * w.w;
		double x = r.hasShows ? r.value : 0;
		if (w.values.size() >= 2) {
			size_t best = 0;
			for (size_t i = 1; i < w.values.size(); i++) if (std::fabs(w.values[i] - x) < std::fabs(w.values[best] - x)) best = i;
			if (next && best + 1 < w.values.size()) best++;
			else if (!next && best > 0) best--;
			else return false;
			set(w.values[best]);
		} else {
			double stp = w.step > 0 ? w.step : (w.hi - w.lo) / 10;
			set(std::clamp(x + (next ? stp : -stp), w.lo, w.hi));
		}
		return true;
	}
	if (w.type == "lever") {
		double lab = w.label.empty() ? 0 : std::min(15.0, 0.09 * w.h);
		double y0 = 0.08 * w.h, y1 = w.h - lab - 0.08 * w.h;
		double f = std::clamp((y1 - my) / (y1 - y0), 0.0, 1.0);
		set(w.lo + f * (w.hi - w.lo));
		return true;
	}
	return false;
}

Reading Panels::Read (const Widget &w, const WState &st) const
{
	Reading r;
	if (st.value >= 0) r.value = Val(st.value);
	else if (st.shows >= 0) { r.value = Val(st.shows); }
	r.hasShows = st.shows >= 0;
	if (w.IsControl() && st.shows >= 0) r.value = Val(st.shows);
	r.when = st.when >= 0 && Val(st.when) != 0.0;
	r.lit = st.lit >= 0 && Val(st.lit) != 0.0;
	r.enabled = Enabled(st);
	for (int c : st.cells) r.cells.push_back(Val(c) != 0.0);
	r.cover = st.cover; r.pressed = st.pressed;
	if (w.type == "attitude") {
		v->HorizonInvRot(_V(0, 1, 0), r.up);
		r.pitch = v->GetPitch() * DEG;
		double h = 0;
		oapiGetHeading(v->GetHandle(), &h);
		r.heading = h * DEG;
	}
	return r;
}

void Panels::Apply (const Widget &w, const Click &c)
{
	if (!c.action.empty()) b->RunAction(c.action);
	else if (!c.channel.empty() && !b->SetChannel(c.channel, c.value))
		LOGOUT_WARN("Vessel %s: panel widget %s: cannot set %s", v->GetName(), w.id.c_str(), c.channel.c_str());
}

bool Panels::Mouse (int id, int event, int mx, int my, void *context)
{
	(void)id;
	if (!context || cur < 0) return false;
	const Area &a = *(const Area*)context;
	PState &p = ps[cur];
	if (a.widget < 0 || a.widget >= (int)p.p->widgets.size()) return false;
	const Widget &w = p.p->widgets[a.widget];
	WState &st = p.ws[a.widget];
	if (a.part) { // an MFD's buttons
		int slot = MfdSlot(w.slot);
		PanelPainter::MfdGeo g = PanelPainter::Geo(w);
		if (a.part == 3) {
			int i = std::clamp((int)(mx / (g.side / 3)), 0, 2);
			static const DWORD keys[3] = {OAPI_KEY_ESCAPE, OAPI_KEY_F1, OAPI_KEY_GRAVE};
			if (event & PANEL_MOUSE_LBDOWN) oapiSendMFDKey(slot, keys[i]);
			return true;
		}
		int bt = std::clamp((int)(my / g.pitch), 0, 5) + (a.part == 2 ? 6 : 0);
		return oapiProcessMFDButton(slot, bt, event);
	}
	Reading r = Read(w, st);
	Click c;
	bool used = ControlClick(w, event, mx, my, r, c);
	if (st.cover != r.cover || st.pressed != r.pressed) { st.cover = r.cover; st.pressed = r.pressed; st.sig.clear(); }
	Apply(w, c);
	return used;
}

// ---- drawing ----------------------------------------------------------------

std::vector<double> Signature (const Widget &w, const Reading &r)
{
	std::vector<double> s;
	const std::string &t = w.type;
	if (t == "dial" || t == "bar" || t == "lever" || t == "knob") s.push_back(std::round((r.value - w.lo) / (w.hi - w.lo) * 2000));
	else if (t == "tape") s.push_back(std::round(r.value / ((w.span > 0 ? w.span : (w.hi - w.lo) / 4) / 1000)));
	else if (t == "number") s.push_back(std::round(r.value * std::pow(10.0, std::clamp(w.decimals, 0, 6))));
	else if (t == "lamp") s.push_back(r.when);
	else if (t == "warnings") for (bool c : r.cells) s.push_back(c);
	else if (t == "switch" || t == "guarded") { s.push_back(SwitchPosition(w, r)); s.push_back(r.cover); }
	else if (t == "button") { s.push_back(r.lit); s.push_back(r.pressed); }
	else if (t == "attitude") {
		s.push_back(std::round(r.up.x * 2000)); s.push_back(std::round(r.up.y * 2000)); s.push_back(std::round(r.pitch * 10));
		s.push_back(std::round(r.heading));
	} else if (t == "mfd") {
		int slot = MfdSlot(w.slot);
		for (int i = 0; i < 12; i++) { const char *l = oapiMFDButtonLabel(slot, i); double hsh = 0; if (l) for (const char *c = l; *c; c++) hsh = hsh * 31 + *c; s.push_back(hsh); }
	}
	if (w.IsControl()) s.push_back(r.enabled);
	return s;
}

// one widget, as it reads (the painter's set: classic or flat)
void DrawWidget (PanelPainter &d, const Widget &w, const Reading &r)
{
	const std::string &t = w.type;
	const bool fl = d.pl.flat; // (the plate's style picks the drawing set)
	const bool en = r.enabled;
	if (t == "dial") fl ? d.FDial(w, r.value) : d.Dial(w, r.value);
	else if (t == "tape") fl ? d.FTape(w, r.value) : d.Tape(w, r.value);
	else if (t == "bar") fl ? d.FBar(w, r.value) : d.Bar(w, r.value);
	else if (t == "number") fl ? d.FNumber(w, r.value) : d.Number(w, r.value);
	else if (t == "lamp") fl ? d.FLampFace(w.x, w.y, w.w, w.h, w.label, w.colour, r.when) : d.Lamp(w, r.when);
	else if (t == "warnings") fl ? d.FWarnings(w, r.cells) : d.Warnings(w, r.cells);
	else if (t == "switch" || t == "guarded") {
		int n = SwitchPositions(w), pos = SwitchPosition(w, r);
		if (fl) {
			bool on = !w.action.empty() ? (r.hasShows && r.value >= 0.5) : PositionValue(w, pos, n) != 0.0;
			d.FToggle(w, pos, n, t == "guarded", r.cover, en, on);
		} else d.Toggle(w, pos, n, t == "guarded", r.cover, en);
	}
	else if (t == "button") fl ? d.FButton(w, r.lit, r.pressed, en) : d.Button(w, r.lit, r.pressed, en);
	else if (t == "knob") fl ? d.FKnob(w, r.value, en) : d.Knob(w, r.value, en);
	else if (t == "lever") fl ? d.FLever(w, r.value, en) : d.Lever(w, r.value, en);
	else if (t == "mfd") {
		fl ? d.FMfd(w, MfdSlot(w.slot)) : d.Mfd(w, MfdSlot(w.slot));
		if (r.preview) { // (the editor's bench: no live display; the screen's place)
			PanelPainter::MfdGeo g = PanelPainter::Geo(w);
			d.Rect(g.sx, g.sy, g.side, g.side, C(6, 10, 8));
			d.Text(g.sx + g.side / 2, g.sy + g.side / 2, "MFD  " + w.slot, g.side * 0.07, fl ? C(T_DIM) : C(90, 200, 110), 0, true);
		}
	}
	else if (t == "attitude") d.Attitude(w, r.up, r.pitch, r.heading);
}

void Panels::PublishAnchors (const PState &p) const
{
	Panel2D *p2 = g_pane ? g_pane->GetPanel2D() : nullptr;
	if (!p2) return;
	char name[256];
	auto put = [&](const std::string &n, double x, double y) {
		float sx, sy;
		p2->PanelToScreen(x, y, sx, sy);
		uianchor::Set(n.c_str(), sx, sy);
	};
	for (size_t k = 0; k < p.p->widgets.size(); k++) {
		const Widget &w = p.p->widgets[k];
		const WState &st = p.ws[k];
		std::string base = "panel." + w.id;
		put(base, w.x + 0.5 * w.w, w.y + 0.5 * w.h);
		if (w.type == "dial") { // the needle's tip (as drawn: PanelPainter::Dial)
			double R = 0.5 * std::min(w.w, w.h), f = std::clamp((Val(st.value) - w.lo) / (w.hi - w.lo), -0.03, 1.03);
			if (!std::isfinite(f)) f = 0;
			double a = (225.0 - 270.0 * f) * PI / 180.0;
			put(base + ".needle", w.x + 0.5 * w.w + std::cos(a) * R * 0.84, w.y + 0.5 * w.h - std::sin(a) * R * 0.84);
		}
		if (w.type == "switch" || w.type == "guarded") { put(base + ".up", w.x + 0.5 * w.w, w.y + 0.3 * w.h); put(base + ".down", w.x + 0.5 * w.w, w.y + 0.75 * w.h); }
		else if (w.type == "knob") { put(base + ".prev", w.x + 0.25 * w.w, w.y + 0.5 * w.h); put(base + ".next", w.x + 0.75 * w.w, w.y + 0.5 * w.h); }
		else if (w.type == "lever") {
			double lab = w.label.empty() ? 0 : std::min(15.0, 0.09 * w.h);
			put(base + ".top", w.x + 0.5 * w.w, w.y + 0.08 * w.h); put(base + ".bottom", w.x + 0.5 * w.w, w.y + w.h - lab - 0.08 * w.h);
		} else if (w.type == "mfd") {
			PanelPainter::MfdGeo g = PanelPainter::Geo(w);
			for (int i = 0; i < 12; i++) {
				snprintf(name, sizeof(name), "%s.btn%d", base.c_str(), i);
				put(name, i < 6 ? g.sx - 0.5 * g.bw : g.sx + g.side + 0.5 * g.bw, g.sy + (i % 6 + 0.5) * g.pitch);
			}
			for (int i = 0; i < 3; i++) {
				snprintf(name, sizeof(name), "%s.btn%d", base.c_str(), 12 + i);
				put(name, g.sx + g.side * (0.2 + 0.3 * i), g.by + 0.5 * g.bh);
			}
		}
	}
}

bool Panels::Redraw (int id, int event, SURFHANDLE surf, void *context)
{
	(void)id; (void)context;
	if (cur < 0 || !surf) return false;
	PState &p = ps[cur];
	const vdef::cockpit::Panel &pn = *p.p;
	if (uianchor::Enabled()) PublishAnchors(p);
	double lit = p.backlight >= 0 ? (Val(p.backlight) != 0.0) : 0.0;
	bool full = event == PANEL_REDRAW_INIT || lit != p.lit;
	// [relight] the classic set lit by the cockpit's light: drawn again when it moves
	static const bool relightOff = [] { const char *e = getenv("ORBITER_PANEL_RELIGHT"); return e && *e == '0'; }(); // (0: as before, for comparisons)
	const bool relit = PlateOf(pn.style).flat == false && atlas && atlas->relit && !relightOff;
	oapi::SpriteLight light{};
	if (relit) {
		light = CockpitLight(v, lit != 0.0);
		if (!p.lightSet || LightMoved(light, p.light)) full = true;
	}
	std::vector<std::vector<double>> sig(pn.widgets.size());
	std::vector<Reading> rd(pn.widgets.size());
	bool any = full;
	for (size_t k = 0; k < pn.widgets.size(); k++) {
		const Widget &w = pn.widgets[k];
		if (w.type == "label" || w.type == "frame") continue;
		rd[k] = Read(w, p.ws[k]);
		sig[k] = Signature(w, rd[k]);
		if (sig[k] != p.ws[k].sig) any = true;
	}
	if (!any) return false;
	oapi::Sketchpad *skp = oapiGetSketchpad(surf);
	if (!skp) return false;
	PanelPainter d{skp, p.s, &fonts, PlateOf(pn.style), lit != 0.0, false};
	d.mmu = pn.mmPerUnit;
	if (!d.pl.flat) d.atlas = atlas.get(); // (the classic set's sprites)
	if (relit && full) {
		d.SetLight(&light); p.light = light, p.lightSet = true;
		static const bool logLight = getenv("ORBITER_PANEL_RELIGHT_LOG") != nullptr; // (the tests compare with Utils/PanelKit/lightmodel.py)
		if (logLight) LOGOUT("Panels: light: sun %.4f %.4f %.4f E %.4f sky %.4f %.4f %.4f ground %.4f %.4f %.4f up %.4f %.4f %.4f flood %.3f cabin %.4f",
			light.sun[0], light.sun[1], light.sun[2], light.sunE, light.sky[0], light.sky[1], light.sky[2], light.ground[0], light.ground[1], light.ground[2],
			light.up[0], light.up[1], light.up[2], light.flood[0], light.cabin);
	}
	else if (relit) d.SetLight(&p.light); // (a partial redraw: the light it was drawn in)
	if (full) {
		d.PlateAll(pn);
		for (const Widget &w : pn.widgets) if (w.type == "frame") d.Frame(w);
		for (const Widget &w : pn.widgets) if (w.type == "label") d.Label(w);
	}
	for (size_t k = 0; k < pn.widgets.size(); k++) {
		const Widget &w = pn.widgets[k];
		WState &st = p.ws[k];
		if (w.type == "label" || w.type == "frame") continue;
		if (!full && sig[k] == st.sig) continue;
		st.sig = sig[k];
		if (!full) d.Clear(w);
		d.seed = Fnv(pn.id + "/" + w.id); // [relight] (its sprites' variants: as the workbench's preview)
		DrawWidget(d, w, rd[k]);
	}
	p.lit = lit;
	oapiReleaseSketchpad(skp);
	return true;
}

} // namespace generic_vessel
