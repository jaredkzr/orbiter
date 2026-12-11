// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "Sketchpad.h"
#include "Fonts.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

	// Points are moved slightly off the pixel centres, so that lines along
	// rows or columns don't depend on the rasteriser's tie-breaking rule.
	constexpr float CENTRE = 0.5f - 1.0f / 64.0f;
	constexpr float DASH_ON = 18.0f, DASH_OFF = 6.0f; // dash pattern [pixels per unit pen width]

	float Cross (float ax, float ay, float bx, float by) { return ax * by - ay * bx; }

	// opacity of a colour 0xAABBGGRR (alpha 0: opaque, as for colours without one)
	float AlphaOf (DWORD c) { DWORD a = c >> 24; return a ? a / 255.0f : 1.0f; }

} // namespace

VkPen::VkPen (int s, int w, DWORD c) : oapi::Pen (s, w, c), style(s), width((float)std::max (1, w)), fwidth(width)
{
	ColorRefToLinear (c, AlphaOf (c), col);
}

VkBrush::VkBrush (DWORD c) : oapi::Brush (c)
{
	ColorRefToLinear (c, AlphaOf (c), col);
}

// ======================================================================

VkSketchpad::VkSketchpad (Renderer2D *r, FontManager *f, VkTexture *t)
	: oapi::Sketchpad ((SURFHANDLE)t), r2d(r), fonts(f), tgt(t)
{
	valid = r2d->Begin (tgt);
	textColRef = 0x000000;
	bkColRef = 0xFFFFFF;
	ColorRefToLinear (textColRef, 1.0f, textCol);
	ColorRefToLinear (bkColRef, 1.0f, bkCol);
}

VkSketchpad::~VkSketchpad ()
{
	r2d->Flush ();
}

DrawState2D VkSketchpad::SolidState ()
{
	// other sketchpads may have drawn to a different target in the meantime
	r2d->Begin (tgt);
	DrawState2D st;
	st.clip = clip;
	return st;
}

VkFont *VkSketchpad::CurrentFont ()
{
	if (font) return font;
	if (!defFont) defFont.reset (fonts->Create (-14, true, "Sans", 0, 400, FONT_NORMAL, 0, 0.0f));
	return defFont.get();
}

// ======================================================================
// State

oapi::Font *VkSketchpad::SetFont (oapi::Font *f)
{
	oapi::Font *prev = font;
	font = (VkFont*)f;
	return prev;
}

oapi::Pen *VkSketchpad::SetPen (oapi::Pen *p)
{
	oapi::Pen *prev = pen;
	pen = (VkPen*)p;
	return prev;
}

oapi::Brush *VkSketchpad::SetBrush (oapi::Brush *b)
{
	oapi::Brush *prev = brush;
	brush = (VkBrush*)b;
	return prev;
}

void VkSketchpad::SetTextAlign (TAlign_horizontal h, TAlign_vertical v)
{
	tah = h, tav = v;
}

DWORD VkSketchpad::SetTextColor (DWORD col)
{
	DWORD prev = textColRef;
	textColRef = col;
	ColorRefToLinear (col, AlphaOf (col), textCol);
	return prev;
}

DWORD VkSketchpad::SetBackgroundColor (DWORD col)
{
	DWORD prev = bkColRef;
	bkColRef = col;
	ColorRefToLinear (col, 1.0f, bkCol);
	return prev;
}

void VkSketchpad::SetBackgroundMode (BkgMode mode)
{
	bkOpaque = (mode == BK_OPAQUE);
}

DWORD VkSketchpad::GetCharSize ()
{
	VkFont *f = CurrentFont ();
	if (!f) return 0;
	return ((DWORD)f->atlas->avgWidth << 16) | (DWORD)(f->atlas->CellHeight() & 0xFFFF);
}

DWORD VkSketchpad::GetTextWidth (const char *str, int len)
{
	VkFont *f = CurrentFont ();
	if (!f || !str) return 0;
	if (!len) len = (int)strlen (str);
	return (DWORD)f->atlas->TextWidth (str, len, f->spacing);
}

void VkSketchpad::SetOrigin (int x, int y)
{
	ox = x, oy = y;
}

void VkSketchpad::GetOrigin (int *x, int *y) const
{
	*x = ox, *y = oy;
}

void VkSketchpad::GetRenderSurfaceSize (LPSIZE size)
{
	VkExtent2D ext = r2d->TargetSize ();
	size->cx = ext.width, size->cy = ext.height;
}

void VkSketchpad::QuickPen (DWORD color, float width, DWORD style)
{
	quickPen = std::make_unique<VkPen> ((int)style, (int)std::lround (width), color);
	quickPen->width = std::max (1.0f, width);
	quickPen->fwidth = width;
	pen = quickPen.get();
}

void VkSketchpad::QuickBrush (DWORD color)
{
	quickBrush = std::make_unique<VkBrush> (color);
	brush = quickBrush.get();
}

void VkSketchpad::ClipRect (const LPRECT r)
{
	if (r && r->right > r->left && r->bottom > r->top)
		clip = { { r->left + ox, r->top + oy }, { (uint32_t)(r->right - r->left), (uint32_t)(r->bottom - r->top) } };
	else
		clip = { { 0, 0 }, { 0, 0 } };
}

// ======================================================================
// Primitives

void VkSketchpad::Tri (const DrawState2D &st, P a, P b, P c, const float col[4])
{
	Vtx2D *v = r2d->AddTris (st, 3);
	if (!v) return;
	v[0] = { a.x, a.y, 0, 0, col[0], col[1], col[2], col[3] };
	v[1] = { b.x, b.y, 0, 0, col[0], col[1], col[2], col[3] };
	v[2] = { c.x, c.y, 0, 0, col[0], col[1], col[2], col[3] };
}

void VkSketchpad::Segment (P a, P b, float w, const float col[4])
{
	float dx = b.x - a.x, dy = b.y - a.y;
	float len = std::sqrt (dx*dx + dy*dy);
	if (len < 1e-4f) return;
	float nx = -dy / len * w * 0.5f, ny = dx / len * w * 0.5f;
	DrawState2D st = SolidState ();
	P p0{ a.x + nx, a.y + ny }, p1{ b.x + nx, b.y + ny }, p2{ b.x - nx, b.y - ny }, p3{ a.x - nx, a.y - ny };
	Tri (st, p0, p1, p2, col);
	Tri (st, p0, p2, p3, col);
}

void VkSketchpad::Stroke (const P *pts, int n, bool closed)
{
	if (!pen || pen->style == 0 || n < 2) return;
	float w = pen->width;
	int nseg = closed ? n : n - 1;
	for (int i = 0; i < nseg; i++) {
		P a = pts[i], b = pts[(i + 1) % n];
		if (pen->style == 2) {
			// dashed: split the segment according to the running dash pattern
			float on = DASH_ON * w, period = (DASH_ON + DASH_OFF) * w;
			float dx = b.x - a.x, dy = b.y - a.y;
			float len = std::sqrt (dx*dx + dy*dy);
			float s = 0.0f;
			while (s < len) {
				float ph = std::fmod (dashPos, period);
				float step = (ph < on) ? std::min (on - ph, len - s) : std::min (period - ph, len - s);
				if (ph < on)
					Segment ({ a.x + dx * s / len, a.y + dy * s / len }, { a.x + dx * (s + step) / len, a.y + dy * (s + step) / len }, w, pen->col);
				s += step;
				dashPos += step;
				if (step <= 0.0f) break;
			}
		} else {
			Segment (a, b, w, pen->col);
		}
		// fill the joints of wide lines
		if (w > 1.5f && (closed || i < nseg - 1)) {
			float h = w * 0.5f;
			DrawState2D st = SolidState ();
			Tri (st, { b.x - h, b.y - h }, { b.x + h, b.y - h }, { b.x + h, b.y + h }, pen->col);
			Tri (st, { b.x - h, b.y - h }, { b.x + h, b.y + h }, { b.x - h, b.y + h }, pen->col);
		}
	}
}

void VkSketchpad::Fill (const P *pts, int n)
{
	if (!brush || n < 3) return;
	DrawState2D st = SolidState ();

	// ear clipping triangulation of a simple polygon
	std::vector<int> idx;
	idx.reserve (n);
	for (int i = 0; i < n; i++)
		if (idx.empty() || pts[i].x != pts[idx.back()].x || pts[i].y != pts[idx.back()].y) idx.push_back (i);
	if (idx.size() > 1 && pts[idx.front()].x == pts[idx.back()].x && pts[idx.front()].y == pts[idx.back()].y) idx.pop_back();
	if (idx.size() < 3) return;
	float area = 0.0f;
	for (size_t i = 0; i < idx.size(); i++) {
		const P &a = pts[idx[i]], &b = pts[idx[(i + 1) % idx.size()]];
		area += Cross (a.x, a.y, b.x, b.y);
	}
	float sgn = (area >= 0.0f) ? 1.0f : -1.0f;

	while (idx.size() > 3) {
		size_t m = idx.size();
		bool found = false;
		for (size_t i = 0; i < m; i++) {
			const P &a = pts[idx[(i + m - 1) % m]], &b = pts[idx[i]], &c = pts[idx[(i + 1) % m]];
			float cr = Cross (b.x - a.x, b.y - a.y, c.x - b.x, c.y - b.y) * sgn;
			if (cr <= 0.0f) continue; // reflex or degenerate
			bool inside = false;
			for (size_t j = 0; j < m && !inside; j++) {
				if (j == i || j == (i + 1) % m || j == (i + m - 1) % m) continue;
				const P &p = pts[idx[j]];
				float d0 = Cross (b.x - a.x, b.y - a.y, p.x - a.x, p.y - a.y) * sgn;
				float d1 = Cross (c.x - b.x, c.y - b.y, p.x - b.x, p.y - b.y) * sgn;
				float d2 = Cross (a.x - c.x, a.y - c.y, p.x - c.x, p.y - c.y) * sgn;
				inside = (d0 >= 0.0f && d1 >= 0.0f && d2 >= 0.0f);
			}
			if (inside) continue;
			Tri (st, a, b, c, brush->col);
			idx.erase (idx.begin() + i);
			found = true;
			break;
		}
		if (!found) break; // not a simple polygon: fan the remainder
	}
	for (size_t i = 1; i + 1 < idx.size(); i++)
		Tri (st, pts[idx[0]], pts[idx[i]], pts[idx[i + 1]], brush->col);
}

void VkSketchpad::Pixel (int x, int y, DWORD col)
{
	float c[4];
	ColorRefToLinear (col, 1.0f, c);
	x += ox, y += oy;
	r2d->Quad (SolidState (), (float)x, (float)y, (float)(x + 1), (float)(y + 1), 0, 0, 0, 0, c);
}

void VkSketchpad::MoveTo (int x, int y)
{
	curx = x, cury = y;
	dashPos = 0.0f;
}

void VkSketchpad::LineTo (int x, int y)
{
	P p[2] = { { curx + ox + CENTRE, cury + oy + CENTRE }, { x + ox + CENTRE, y + oy + CENTRE } };
	Stroke (p, 2, false);
	curx = x, cury = y;
}

void VkSketchpad::Line (int x0, int y0, int x1, int y1)
{
	MoveTo (x0, y0);
	LineTo (x1, y1);
}

void VkSketchpad::Rectangle (int x0, int y0, int x1, int y1)
{
	if (x0 > x1) std::swap (x0, x1);
	if (y0 > y1) std::swap (y0, y1);
	x0 += ox, x1 += ox, y0 += oy, y1 += oy;
	DrawState2D st = SolidState ();
	if (brush)
		r2d->Quad (st, (float)x0, (float)y0, (float)x1, (float)y1, 0, 0, 0, 0, brush->col);
	if (!pen || pen->style == 0) return;
	if (pen->style == 2) {
		P p[4] = { { x0 + CENTRE, y0 + CENTRE }, { x1 - 1 + CENTRE, y0 + CENTRE },
		           { x1 - 1 + CENTRE, y1 - 1 + CENTRE }, { x0 + CENTRE, y1 - 1 + CENTRE } };
		dashPos = 0.0f;
		Stroke (p, 4, true);
		return;
	}
	float w = std::max (1.0f, std::round (pen->width));
	float fx0 = (float)x0, fx1 = (float)x1, fy0 = (float)y0, fy1 = (float)y1;
	if (fx1 - fx0 <= 2*w || fy1 - fy0 <= 2*w) {
		r2d->Quad (st, fx0, fy0, fx1, fy1, 0, 0, 0, 0, pen->col);
		return;
	}
	r2d->Quad (st, fx0, fy0, fx1, fy0 + w, 0, 0, 0, 0, pen->col);
	r2d->Quad (st, fx0, fy1 - w, fx1, fy1, 0, 0, 0, 0, pen->col);
	r2d->Quad (st, fx0, fy0 + w, fx0 + w, fy1 - w, 0, 0, 0, 0, pen->col);
	r2d->Quad (st, fx1 - w, fy0 + w, fx1, fy1 - w, 0, 0, 0, 0, pen->col);
}

void VkSketchpad::Ellipse (int x0, int y0, int x1, int y1)
{
	if (x0 > x1) std::swap (x0, x1);
	if (y0 > y1) std::swap (y0, y1);
	float cx = 0.5f * (x0 + x1) + ox, cy = 0.5f * (y0 + y1) + oy;
	float rx = 0.5f * (x1 - x0), ry = 0.5f * (y1 - y0);
	if (rx <= 0.0f || ry <= 0.0f) return;
	int n = std::clamp ((int)(2.0f * 3.14159265f * std::max (rx, ry) / 3.0f), 12, 180);
	std::vector<P> p (n);
	if (brush) {
		for (int i = 0; i < n; i++) {
			float a = 2.0f * 3.14159265f * i / n;
			p[i] = { cx + rx * std::cos (a), cy + ry * std::sin (a) };
		}
		Fill (p.data(), n);
	}
	if (pen && pen->style) {
		float h = 0.5f * pen->width;
		for (int i = 0; i < n; i++) {
			float a = 2.0f * 3.14159265f * i / n;
			p[i] = { cx + std::max (0.0f, rx - h) * std::cos (a), cy + std::max (0.0f, ry - h) * std::sin (a) };
		}
		dashPos = 0.0f;
		Stroke (p.data(), n, true);
	}
}

void VkSketchpad::Polygon (const oapi::IVECTOR2 *pt, int npt)
{
	if (npt < 2) return;
	std::vector<P> p (npt);
	for (int i = 0; i < npt; i++) p[i] = { pt[i].x + ox + CENTRE, pt[i].y + oy + CENTRE };
	Fill (p.data(), npt);
	dashPos = 0.0f;
	Stroke (p.data(), npt, true);
}

void VkSketchpad::Polyline (const oapi::IVECTOR2 *pt, int npt)
{
	if (npt < 2) return;
	std::vector<P> p (npt);
	for (int i = 0; i < npt; i++) p[i] = { pt[i].x + ox + CENTRE, pt[i].y + oy + CENTRE };
	dashPos = 0.0f;
	Stroke (p.data(), npt, false);
}

// ======================================================================
// Text

bool VkSketchpad::Text (int x, int y, const char *str, int len)
{
	VkFont *f = CurrentFont ();
	if (!f || !str) return false;
	if (len < 0) len = (int)strlen (str);
	const GlyphAtlas &at = *f->atlas;
	if (!at.tex) return false;
	x += ox, y += oy;

	int w = (int)GetTextWidth (str, len);
	float lx0 = (tah == CENTER) ? -(float)(w / 2) : (tah == RIGHT) ? -(float)w : 0.0f;
	float base = (tav == TOP) ? (float)at.ascent : (tav == BOTTOM) ? -(float)at.descent : 0.0f;
	float ca = std::cos (f->angle), sa = std::sin (f->angle);
	bool rotated = (f->angle != 0.0f) || f->synthItalic;
	float shear = f->synthItalic ? 0.2f : 0.0f;
	auto Xf = [&](float lx, float ly) -> P {
		lx += shear * (base - ly);
		return { x + lx * ca + ly * sa, y - lx * sa + ly * ca };
	};
	auto LocalQuad = [&](const DrawState2D &st, float lx0, float ly0, float lx1, float ly1,
		float u0, float v0, float u1, float v1, const float col[4]) {
		Vtx2D *v = r2d->AddTris (st, 6);
		if (!v) return;
		P a = Xf (lx0, ly0), b = Xf (lx1, ly0), c = Xf (lx1, ly1), d = Xf (lx0, ly1);
		Vtx2D va{ a.x, a.y, u0, v0, col[0], col[1], col[2], col[3] };
		Vtx2D vb{ b.x, b.y, u1, v0, col[0], col[1], col[2], col[3] };
		Vtx2D vc{ c.x, c.y, u1, v1, col[0], col[1], col[2], col[3] };
		Vtx2D vd{ d.x, d.y, u0, v1, col[0], col[1], col[2], col[3] };
		v[0] = va, v[1] = vb, v[2] = vc, v[3] = va, v[4] = vc, v[5] = vd;
	};

	if (bkOpaque)
		LocalQuad (SolidState (), lx0, base - at.ascent, lx0 + w, base + at.descent, 0, 0, 0, 0, bkCol);

	DrawState2D st = SolidState ();
	st.tex = at.tex;
	st.fetch = !rotated;
	float iw = 1.0f / at.tex->width, ih = 1.0f / at.tex->height;
	float pen_x = lx0;
	for (const char *p = str, *end = str + len; p < end; ) {
		const GlyphAtlas::Glyph &g = at.glyph[GlyphAtlas::NextChar (p, end)];
		if (g.w > 0 && g.h > 0) {
			float gx0 = pen_x + g.xoff, gy0 = base + g.yoff;
			if (st.fetch) gx0 = std::round (gx0);
			if (st.fetch)
				LocalQuad (st, gx0, gy0, gx0 + g.w, gy0 + g.h,
					(float)g.ax, (float)g.ay, (float)(g.ax + g.w), (float)(g.ay + g.h), textCol);
			else
				LocalQuad (st, gx0, gy0, gx0 + g.w, gy0 + g.h,
					g.ax * iw, g.ay * ih, (g.ax + g.w) * iw, (g.ay + g.h) * ih, textCol);
		}
		pen_x += g.advance + f->spacing;
	}

	float th = std::max (1.0f, std::round (at.CellHeight() / 16.0f));
	if (f->style & FONT_UNDERLINE) {
		float uy = base + std::max (1.0f, std::round (at.descent * 0.4f));
		LocalQuad (SolidState (), lx0, uy, lx0 + w, uy + th, 0, 0, 0, 0, textCol);
	}
	if (f->style & FONT_STRIKEOUT) {
		float sy = base - std::round (at.ascent * 0.3f);
		LocalQuad (SolidState (), lx0, sy, lx0 + w, sy + th, 0, 0, 0, 0, textCol);
	}
	return true;
}

// ======================================================================
// Surface copies

void VkSketchpad::CopyRect (const SURFHANDLE hSrc, const LPRECT src, int tx, int ty)
{
	VkTexture *s = (VkTexture*)hSrc;
	if (!s || !src) return;
	r2d->Blit (tgt, tx + ox, ty + oy, src->right - src->left, src->bottom - src->top,
		s, src->left, src->top, src->right - src->left, src->bottom - src->top, false);
}

void VkSketchpad::StretchRect (const SURFHANDLE hSrc, const LPRECT src, const LPRECT t)
{
	VkTexture *s = (VkTexture*)hSrc;
	if (!s) return;
	RECT sr = src ? *src : RECT{ 0, 0, (LONG)s->width, (LONG)s->height };
	VkExtent2D ext = r2d->TargetSize ();
	RECT tr = t ? *t : RECT{ 0, 0, (LONG)ext.width, (LONG)ext.height };
	r2d->Blit (tgt, tr.left + ox, tr.top + oy, tr.right - tr.left, tr.bottom - tr.top,
		s, sr.left, sr.top, sr.right - sr.left, sr.bottom - sr.top, false);
}

void VkSketchpad::ColorKey (const SURFHANDLE hSrc, const LPRECT src, int tx, int ty)
{
	VkTexture *s = (VkTexture*)hSrc;
	if (!s || !src) return;
	uint32_t prev = s->ckey;
	if (s->ckey == VkTexture::NO_CKEY) s->ckey = 0;
	r2d->Blit (tgt, tx + ox, ty + oy, src->right - src->left, src->bottom - src->top,
		s, src->left, src->top, src->right - src->left, src->bottom - src->top, true);
	r2d->Flush (); // the colour key is part of the batch state
	s->ckey = prev;
}

// [panels] Sprites: a source rectangle drawn onto any quad, alpha-blended
// (the 2D panels' photoreal widgets). CopyRect and StretchRect keep their
// copy blend.

void VkSketchpad::CopyTetragon (const SURFHANDLE hSrc, const LPRECT src, const oapi::FVECTOR2 pt[4])
{
	VkTexture *s = (VkTexture*)hSrc;
	if (!s || !pt || s == tgt || !s->width || !s->height) return;
	RECT sr = src ? *src : RECT{ 0, 0, (LONG)s->width, (LONG)s->height };
	DrawState2D st = SolidState ();
	st.tex = s;
	st.blend = Blend2D::Alpha;
	// [relight] lit: the vertex colour carries the sprite's turn on the screen (its top edge's direction)
	float tc = 1, ts = 0;
	if (spriteLit && Renderer2D::CanLight (s)) {
		st.lit = true;
		r2d->SetLight (spriteLight);
		float dx = pt[1].x - pt[0].x, dy = pt[1].y - pt[0].y, l = std::sqrt (dx * dx + dy * dy);
		if (l > 0) tc = dx / l, ts = dy / l;
	}
	Vtx2D *v = r2d->AddTris (st, 6);
	if (!v) return;
	const float u0 = (float)sr.left / s->width, v0 = (float)sr.top / s->height;
	const float u1 = (float)sr.right / s->width, v1 = (float)sr.bottom / s->height;
	const float uv[4][2] = { { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } };
	static const int tri[6] = { 0, 1, 2, 0, 2, 3 };
	for (int i = 0; i < 6; i++) {
		int k = tri[i];
		v[i] = st.lit ? Vtx2D{ pt[k].x + ox, pt[k].y + oy, uv[k][0], uv[k][1], tc, ts, 0, 1 }
		              : Vtx2D{ pt[k].x + ox, pt[k].y + oy, uv[k][0], uv[k][1], 1, 1, 1, 1 };
	}
}

// [relight] the light of the sprites drawn from now on (NULL: unlit)
bool VkSketchpad::SetSpriteLight (const oapi::SpriteLight *l)
{
	spriteLit = l != nullptr;
	if (!l) return true;
	Light2D g;
	for (int i = 0; i < 3; i++) {
		g.sun[i] = l->sun[i]; g.sky[i] = l->sky[i]; g.ground[i] = l->ground[i];
		g.up[i] = l->up[i]; g.flood[i] = l->flood[i];
	}
	g.sun[3] = l->sunE;
	g.sky[3] = l->cabin;
	g.ground[3] = l->emissive;
	spriteLight = g;
	return true;
}

void VkSketchpad::RotateRect (const SURFHANDLE hSrc, const LPRECT src, int cx, int cy, float angle, float sw, float sh)
{
	VkTexture *s = (VkTexture*)hSrc;
	if (!s) return;
	RECT sr = src ? *src : RECT{ 0, 0, (LONG)s->width, (LONG)s->height };
	float hw = 0.5f * (sr.right - sr.left) * sw, hh = 0.5f * (sr.bottom - sr.top) * sh;
	float c = std::cos (angle), n = std::sin (angle);
	auto at = [&](float x, float y) { return oapi::FVECTOR2 (cx + x * c - y * n, cy + x * n + y * c); };
	oapi::FVECTOR2 q[4] = { at (-hw, -hh), at (hw, -hh), at (hw, hh), at (-hw, hh) };
	CopyTetragon (hSrc, &sr, q);
}

// ======================================================================
// Version 4: anti-aliased drawing

namespace {
	struct V2 { float x, y; };
	V2 Norm (float x, float y) { float l = std::sqrt (x*x + y*y); return l > 1e-6f ? V2{ x / l, y / l } : V2{ 0.0f, 0.0f }; }
}

void VkSketchpad::StrokeAA (const P *in, int n, bool closed, float w, const float col[4])
{
	// drop repeated points
	std::vector<P> p;
	p.reserve (n);
	for (int i = 0; i < n; i++)
		if (p.empty() || std::fabs (in[i].x - p.back().x) + std::fabs (in[i].y - p.back().y) > 1e-3f) p.push_back (in[i]);
	if (closed && p.size() > 2 && std::fabs (p.front().x - p.back().x) + std::fabs (p.front().y - p.back().y) <= 1e-3f) p.pop_back ();
	int m = (int)p.size();
	if (m < 2) return;
	if (m == 2) closed = false;

	// core half width and fringe; thin lines: full fringe, reduced opacity
	float alpha = std::min (1.0f, w);
	float hw = std::max (0.0f, 0.5f * w - 0.5f);
	float fr = 1.0f;
	float c1[4] = { col[0], col[1], col[2], col[3] * alpha };
	float c0[4] = { col[0], col[1], col[2], 0.0f };

	// segment directions
	int nseg = closed ? m : m - 1;
	std::vector<V2> dir (nseg);
	for (int i = 0; i < nseg; i++) {
		const P &a = p[i], &b = p[(i + 1) % m];
		dir[i] = Norm (b.x - a.x, b.y - a.y);
	}
	// per vertex: position (ends extended by half a pixel) and mitred normal
	std::vector<P> pos (m);
	std::vector<V2> nrm (m);
	for (int i = 0; i < m; i++) {
		V2 d0, d1;
		bool hasIn = closed || i > 0, hasOut = closed || i < m - 1;
		if (hasIn) d0 = dir[(i + nseg - 1) % nseg];
		if (hasOut) d1 = dir[i % nseg];
		if (!hasIn) d0 = d1;
		if (!hasOut) d1 = d0;
		V2 n0 = { -d0.y, d0.x }, n1 = { -d1.y, d1.x };
		V2 nm = Norm (n0.x + n1.x, n0.y + n1.y);
		float cs = nm.x * n1.x + nm.y * n1.y;
		float miter = (cs > 0.25f) ? 1.0f / cs : 4.0f; // limit
		nrm[i] = { nm.x * miter, nm.y * miter };
		pos[i] = p[i];
		if (!closed && i == 0) pos[i] = { p[i].x - d1.x * 0.5f, p[i].y - d1.y * 0.5f };
		if (!closed && i == m - 1) pos[i] = { p[i].x + d0.x * 0.5f, p[i].y + d0.y * 0.5f };
	}

	DrawState2D st = SolidState ();
	auto Vtx = [&](Vtx2D &v, const P &q, const V2 &nn, float off, const float c[4]) {
		v = { q.x + nn.x * off, q.y + nn.y * off, 0, 0, c[0], c[1], c[2], c[3] };
	};
	// rows across the strip: -(hw+fr), -hw, +hw, +(hw+fr)
	const float off[4] = { -(hw + fr), -hw, hw, hw + fr };
	const float *rc[4] = { c0, c1, c1, c0 };
	for (int s = 0; s < nseg; s++) {
		int a = s, b = (s + 1) % m;
		int bands = (hw > 0.0f) ? 3 : 2;
		Vtx2D *v = r2d->AddTris (st, 6 * 3);
		if (!v) return;
		int k = 0;
		for (int band = 0; band < 3; band++) {
			int r0 = band, r1 = band + 1;
			if (bands == 2 && band == 1) { // zero-width core: degenerate
				for (int q = 0; q < 6; q++) Vtx (v[k++], pos[a], nrm[a], 0.0f, c0);
				continue;
			}
			Vtx2D va, vb, vc, vd;
			Vtx (va, pos[a], nrm[a], off[r0], rc[r0]);
			Vtx (vb, pos[b], nrm[b], off[r0], rc[r0]);
			Vtx (vc, pos[b], nrm[b], off[r1], rc[r1]);
			Vtx (vd, pos[a], nrm[a], off[r1], rc[r1]);
			v[k++] = va, v[k++] = vb, v[k++] = vc;
			v[k++] = va, v[k++] = vc, v[k++] = vd;
		}
	}
}

void VkSketchpad::FillAA (const P *pts, int n, const float col[4])
{
	if (n < 3) return;
	// the polygon itself, with the brush colour
	VkBrush *keep = brush;
	VkBrush tmp (0);
	memcpy (tmp.col, col, sizeof (tmp.col));
	brush = &tmp;
	Fill (pts, n);
	brush = keep;

	// soft fringe outside each edge
	float area = 0.0f;
	for (int i = 0; i < n; i++) area += Cross (pts[i].x, pts[i].y, pts[(i + 1) % n].x, pts[(i + 1) % n].y);
	float sgn = (area >= 0.0f) ? 1.0f : -1.0f; // outward normal of edge d: sgn * (d.y, -d.x)
	std::vector<V2> en (n);
	for (int i = 0; i < n; i++) {
		const P &a = pts[i], &b = pts[(i + 1) % n];
		V2 d = Norm (b.x - a.x, b.y - a.y);
		en[i] = { sgn * d.y, -sgn * d.x };
	}
	float c0[4] = { col[0], col[1], col[2], 0.0f };
	DrawState2D st = SolidState ();
	for (int i = 0; i < n; i++) {
		int j = (i + 1) % n;
		V2 na = Norm (en[(i + n - 1) % n].x + en[i].x, en[(i + n - 1) % n].y + en[i].y);
		V2 nb = Norm (en[i].x + en[j].x, en[i].y + en[j].y);
		Vtx2D *v = r2d->AddTris (st, 6);
		if (!v) return;
		const P &a = pts[i], &b = pts[j];
		Vtx2D va{ a.x, a.y, 0, 0, col[0], col[1], col[2], col[3] };
		Vtx2D vb{ b.x, b.y, 0, 0, col[0], col[1], col[2], col[3] };
		Vtx2D vc{ b.x + nb.x, b.y + nb.y, 0, 0, c0[0], c0[1], c0[2], 0.0f };
		Vtx2D vd{ a.x + na.x, a.y + na.y, 0, 0, c0[0], c0[1], c0[2], 0.0f };
		v[0] = va, v[1] = vb, v[2] = vc, v[3] = va, v[4] = vc, v[5] = vd;
	}
}

void VkSketchpad::PolylineF (const oapi::FVECTOR2 *pt, int npt, bool closed)
{
	if (!pen || pen->style == 0 || npt < 2) return;
	std::vector<P> p (npt);
	for (int i = 0; i < npt; i++) p[i] = { pt[i].x + ox, pt[i].y + oy };
	if (pen->style == 2) { // dashed: the basic stroke
		dashPos = 0.0f;
		Stroke (p.data(), npt, closed);
		return;
	}
	StrokeAA (p.data(), npt, closed, pen->fwidth, pen->col);
}

void VkSketchpad::PolygonF (const oapi::FVECTOR2 *pt, int npt)
{
	if (npt < 3) return;
	std::vector<P> p (npt);
	for (int i = 0; i < npt; i++) p[i] = { pt[i].x + ox, pt[i].y + oy };
	if (brush) FillAA (p.data(), npt, brush->col);
	if (pen && pen->style) {
		if (pen->style == 2) { dashPos = 0.0f; Stroke (p.data(), npt, true); }
		else StrokeAA (p.data(), npt, true, pen->fwidth, pen->col);
	}
}

void VkSketchpad::Image (const DWORD *pix, int w, int h, float x0, float y0, float x1, float y1, bool smooth)
{
	if (!pix || w < 1 || h < 1) return;
	TextureManager *tm = r2d->Textures ();
	if (!tm) return;
	std::vector<uint8_t> rgba ((size_t)w * h * 4);
	for (size_t i = 0; i < (size_t)w * h; i++) {
		DWORD c = pix[i];
		rgba[4*i+0] = (uint8_t)(c & 0xFF);
		rgba[4*i+1] = (uint8_t)((c >> 8) & 0xFF);
		rgba[4*i+2] = (uint8_t)((c >> 16) & 0xFF);
		rgba[4*i+3] = (uint8_t)(c >> 24);
	}
	VkTexture *tex = tm->CreateRGBA ((uint32_t)w, (uint32_t)h, rgba.data());
	if (!tex) return;
	DrawState2D st = SolidState ();
	st.tex = tex;
	st.fetch = !smooth;
	float white[4] = { 1, 1, 1, 1 };
	x0 += ox, x1 += ox, y0 += oy, y1 += oy;
	if (smooth)
		r2d->Quad (st, x0, y0, x1, y1, 0.0f, 0.0f, 1.0f, 1.0f, white);
	else
		r2d->Quad (st, x0, y0, x1, y1, 0.0f, 0.0f, (float)w, (float)h, white);
	r2d->Flush (); // the texture is released below (its destruction waits for the frame)
	tm->Release (tex);
}
