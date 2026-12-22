// Drawing on the black glass of the DG-V's panel: a rectangle of a page's dynamic texture, in the page's pixels.
#pragma once
#include "Orbitersdk.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

// the fonts, by height in texels and weight; kept while the cockpit lives
class DgvFonts {
public:
	~DgvFonts () { for (auto &f : font) oapiReleaseFont (f.second); }
	oapi::Font *Get (int h, bool bold) {
		oapi::Font *&f = font[h * 2 + bold];
		if (!f) f = oapiCreateFont (-h, true, (char*)"Sans", bold ? FONT_BOLD : FONT_NORMAL);
		return f;
	}
private:
	std::map<int, oapi::Font*> font;
};

struct DgvColour {
	static constexpr DWORD RGB_ (int r, int g, int b) { return (DWORD)(r | g << 8 | b << 16) | 0xFF000000; }
};

class DgvDraw : public DgvColour {
public:
	static constexpr DWORD GREEN = RGB_ (25, 230, 74), WHITE = RGB_ (238, 240, 242), GREY = RGB_ (150, 154, 160), AMBER = RGB_ (255, 176, 40),
		RED = RGB_ (240, 60, 45), BLUE = RGB_ (90, 200, 240), YELLOW = RGB_ (245, 226, 40), BLACK = RGB_ (4, 4, 5);

	// the rectangle x0..x1, y0..y1 of the surface, `scale` texels a page pixel
	DgvDraw (oapi::Sketchpad *s, DgvFonts &f, int x0, int y0, int x1, int y1, double scale)
		: W ((x1 - x0) / scale), H ((y1 - y0) / scale), skp (s), fonts (f), k (scale)
	{
		skp->SetOrigin (x0, y0);
		RECT r = {0, 0, x1 - x0, y1 - y0};
		skp->ClipRect (&r);
		skp->SetBackgroundMode (oapi::Sketchpad::BK_TRANSPARENT);
	}
	~DgvDraw () { skp->ClipRect (nullptr); skp->SetOrigin (0, 0); skp->SetPen (nullptr); skp->SetBrush (nullptr); skp->SetFont (nullptr); }

	void Fill (const std::vector<oapi::FVECTOR2> &p, DWORD col) { skp->SetPen (nullptr); skp->QuickBrush (col); Put (p); skp->PolygonF (q.data (), (int)q.size ()); }
	void Box (double x, double y, double w, double h, DWORD col) { Fill ({P (x, y), P (x + w, y), P (x + w, y + h), P (x, y + h)}, col); }
	void Path (const std::vector<oapi::FVECTOR2> &p, DWORD col, double width = 1.5, bool closed = false) { skp->QuickPen (col, (float)(width * k)); Put (p); skp->PolylineF (q.data (), (int)q.size (), closed); }
	void Line (double x0, double y0, double x1, double y1, DWORD col, double width = 1.5) { Path ({P (x0, y0), P (x1, y1)}, col, width); }
	void Frame (double x, double y, double w, double h, DWORD col, double width = 1.3) { Path ({P (x, y), P (x + w, y), P (x + w, y + h), P (x, y + h)}, col, width, true); }
	// an arc from a0 to a1 [rad], from the top, clockwise
	void Arc (double x, double y, double r, double a0, double a1, DWORD col, double width = 1.5) {
		const int n = std::max (3, (int)(std::fabs (a1 - a0) * r * k / 5));
		std::vector<oapi::FVECTOR2> p;
		for (int i = 0; i <= n; i++) { const double a = a0 + (a1 - a0) * i / n; p.push_back (P (x + r * std::sin (a), y - r * std::cos (a))); }
		Path (p, col, width);
	}
	// text on its base line; align -1 left, 0 middle, 1 right
	void Text (double x, double y, const std::string &s, double size, DWORD col, int align = 0, bool bold = true) {
		skp->SetFont (fonts.Get ((int)std::lround (size * k), bold));
		skp->SetTextColor (col);
		skp->SetTextAlign (align < 0 ? oapi::Sketchpad::LEFT : align ? oapi::Sketchpad::RIGHT : oapi::Sketchpad::CENTER, oapi::Sketchpad::BASELINE);
		skp->Text ((int)std::lround (x * k), (int)std::lround (y * k), s.c_str (), (int)s.size ());
	}
	static oapi::FVECTOR2 P (double x, double y) { return oapi::FVECTOR2 ((float)x, (float)y); }

	const double W, H;
private:
	void Put (const std::vector<oapi::FVECTOR2> &p) { q.clear (); for (auto &a : p) q.push_back (P (a.x * k, a.y * k)); }
	oapi::Sketchpad *skp;
	DgvFonts &fonts;
	double k;
	std::vector<oapi::FVECTOR2> q;
};
