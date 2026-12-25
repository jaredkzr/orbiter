// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "SeaShelter.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace sea {

namespace {

	const double PI_ = 3.14159265358979323846;
	const size_t KEEP[2] = { 48, 12 };   // blocks kept
	const int MARGIN[2] = { 64, 128 };   // cells about a block that are measured with it (10 km; 156 km: the longest fetch)

	uint64_t Key (int ilat, int ilng) { return (uint64_t)ilat << 32 | (uint32_t)ilng; }

	void Transpose (const float *a, int w, int h, float *b) // (b: h wide, w high)
	{
		const int B = 32;
		for (int y0 = 0; y0 < h; y0 += B)
			for (int x0 = 0; x0 < w; x0 += B)
				for (int y = y0; y < std::min (y0 + B, h); y++)
					for (int x = x0; x < std::min (x0 + B, w); x++) b[(size_t)x * h + y] = a[(size_t)y * w + x];
	}

}

double ShelterQ (double s, double wp, double g)
{
	if (s >= 1.0 || g <= 0.0) return 0.0;
	s = std::max (s, 0.01);
	double k0 = wp * wp / g;
	return 0.625 * k0 * k0 * (1.0 / (s * s) - 1.0);
}

Shelter::Shelter (double radius, LandFn l): R (radius), land (std::move (l))
{
}

Shelter::~Shelter ()
{
	{
		std::lock_guard<std::mutex> lk (mtx);
		quit = true;
	}
	cv.notify_all ();
	if (worker.joinable ()) worker.join ();
}

void Shelter::Loop ()
{
	std::unique_lock<std::mutex> lk (mtx);
	for (;;) {
		cv.wait (lk, [&] { return quit || !queue.empty (); });
		if (quit) return;
		uint64_t q = queue.front ();
		queue.erase (queue.begin ());
		lk.unlock ();
		int grid = (int)(q >> 60), ilat = (int)(q >> 32 & 0xfffffff), ilng = (int)(q & 0xffffffff);
		Get (grid, ilat, ilng, true);
		lk.lock ();
	}
}

// a block, made by the caller if it is not there (two callers at once: the
// second waits for the first)
Shelter::BlockRef Shelter::Get (int grid, int ilat, int ilng, bool wait)
{
	const uint64_t key = Key (ilat, ilng);
	std::unique_lock<std::mutex> lk (mtx);
	auto it = blocks[grid].find (key);
	if (it != blocks[grid].end ()) {
		BlockRef b = it->second;
		b->used = ++clock;
		if (b->ready) return b;
		if (!wait) return nullptr;
		cvDone.wait (lk, [&] { return b->ready; });
		return b;
	}
	if (!wait) {
		uint64_t q = (uint64_t)grid << 60 | key;
		if (std::find (queue.begin (), queue.end (), q) == queue.end ()) queue.push_back (q);
		if (!worker.joinable ()) worker = std::thread ([this] { Loop (); });
		cv.notify_one ();
		return nullptr;
	}
	if (blocks[grid].size () >= KEEP[grid]) {
		auto old = blocks[grid].end ();
		for (auto i = blocks[grid].begin (); i != blocks[grid].end (); ++i)
			if (i->second->ready && (old == blocks[grid].end () || i->second->used < old->second->used)) old = i;
		if (old != blocks[grid].end ()) blocks[grid].erase (old);
	}
	BlockRef b = std::make_shared<Block> ();
	b->used = ++clock;
	blocks[grid][key] = b;
	lk.unlock ();
	Sweep (grid, ilat, ilng, *b);
	lk.lock ();
	b->ready = true;
	lk.unlock ();
	cvDone.notify_all ();
	return b;
}

// A block's fetches: per direction one sweep over the cells, a cell's
// fetch being that of the point one cell further upwind (between two cells
// of the last row: that spreads the open directions a little, as
// diffraction does) and the way from there; 0 on land.
void Shelter::Sweep (int grid, int ilat, int ilng, Block &b)
{
	const int nlat = 1 << (LEVEL[grid] - 4), nlng = 2 * nlat, M = MARGIN[grid], W = N + 2 * M;
	const float FM = (float)FETCH_MAX;
	// the land about it
	std::vector<uint8_t> tile ((size_t)N * N);
	std::vector<float> open ((size_t)W * W, 1.0f), openT;
	for (int ty = -1; ty <= 1; ty++)
		for (int tx = -1; tx <= 1; tx++) {
			int la = ilat + ty, lo = ((ilng + tx) % nlng + nlng) % nlng;
			if (la < 0 || la >= nlat || !land (LEVEL[grid], la, lo, tile.data ())) continue;
			int x0 = std::max (0, M + tx * N), x1 = std::min (W, M + (tx + 1) * N);
			int y0 = std::max (0, M + ty * N), y1 = std::min (W, M + (ty + 1) * N);
			for (int y = y0; y < y1; y++)
				for (int x = x0; x < x1; x++)
					open[(size_t)y * W + x] = tile[(size_t)(y - M - ty * N) * N + (x - M - tx * N)] ? 0.0f : 1.0f;
		}
	openT.resize ((size_t)W * W);
	Transpose (open.data (), W, W, openT.data ());
	// (the coarse fetches where the fine sweeps start)
	BlockRef cb[3][3];
	const int ratio = grid == 0 ? 1 << (LEVEL[0] - LEVEL[1]) : 1;
	const int cRows = Rows (1), cCols = 2 * cRows, H = N / 2;
	auto coarse = [&](int d, int y, int x) { // (a cell of the region)
		int gy = std::clamp ((ilat * N + y - M) / ratio, 0, cRows - 1);
		int gx = ilng * N + x - M;
		gx = (int)std::floor ((double)gx / ratio);
		gx = (gx % cCols + cCols) % cCols;
		int by = gy / N, bx = gx / N;
		int iy = by - ilat * N / ratio / N + 1, ix = bx - ilng * N / ratio / N + 1;
		if (ix < 0) ix += cCols / N; else if (ix > 2) ix -= cCols / N;
		BlockRef &r = cb[std::clamp (iy, 0, 2)][std::clamp (ix, 0, 2)];
		if (!r) r = Get (1, by, bx, true);
		return r->dirs[(size_t)d * H * H + (size_t)(gy % N / 2) * H + gx % N / 2] * (FM / 255.0f);
	};
	const double cell = PI_ * R / Rows (grid); // [m] north to south
	const double latc = PI_ / 2.0 - (ilat + 0.5) * PI_ / nlat;
	const double cellx = cell * std::max (cos (latc), 0.02);
	std::vector<float> f ((size_t)W * W), sum ((size_t)W * W, 0.0f), sumT ((size_t)W * W, 0.0f), edge (W);
	if (grid == 1) b.dirs.resize ((size_t)DIRS * H * H);
	for (int d = 0; d < DIRS; d++) {
		const double a = 2.0 * PI_ * (d + 0.5) / DIRS; // (the direction the waves come from)
		const double ux = sin (a) / cellx, uy = -cos (a) / cell; // (cells per metre; y southwards)
		const bool tr = fabs (ux) > fabs (uy);                   // (swept along x: the grid transposed)
		const double maj = tr ? ux : uy, mnr = tr ? uy : ux;
		const float step = (float)(1.0 / fabs (maj)), shift = (float)(mnr / fabs (maj));
		const float *op = tr ? openT.data () : open.data ();
		float *acc = tr ? sumT.data () : sum.data ();
		const int is = (int)std::floor (shift);
		const float fr = shift - is;
		// (rows from the upwind side: upwind is towards +maj)
		const int y0 = maj > 0.0 ? W - 1 : 0, dy = maj > 0.0 ? -1 : 1;
		auto inflow = [&](int y, int x) { return grid == 1 ? FM : tr ? coarse (d, x, y) : coarse (d, y, x); };
		for (int k = 0; k < W; k++) {
			const int y = y0 + k * dy;
			float *row = &f[(size_t)y * W];
			const float *o = op + (size_t)y * W;
			if (k == 0) for (int x = 0; x < W; x++) row[x] = o[x] * inflow (y, x);
			else {
				const float *up = &f[(size_t)(y - dy) * W];
				int xa = std::clamp (-is, 0, W), xb = std::clamp (W - 1 - is, xa, W); // (both neighbours within the row)
				for (int x = 0; x < xa; x++) row[x] = o[x] * inflow (y, x);
				for (int x = xb; x < W; x++) row[x] = o[x] * inflow (y, x);
				const float *__restrict u = up + is;
				float *__restrict r = row;
				for (int x = xa; x < xb; x++) r[x] = o[x] * std::min (u[x] + fr * (u[x + 1] - u[x]) + step, FM);
			}
			float *ac = acc + (size_t)y * W;
			for (int x = 0; x < W; x++) ac[x] += row[x];
		}
		if (grid == 1)
			for (int y = 0; y < H; y++)
				for (int x = 0; x < H; x++) {
					int py = M + 2 * y, px = M + 2 * x;
					b.dirs[(size_t)d * H * H + (size_t)y * H + x] = (uint8_t)(f[tr ? (size_t)px * W + py : (size_t)py * W + px] * (255.0f / FM) + 0.5f);
				}
	}
	Transpose (sumT.data (), W, W, f.data ());
	for (size_t i = 0; i < sum.size (); i++) {
		double m = (sum[i] + f[i]) / (DIRS * FETCH_MAX);
		sum[i] = open[i] > 0.0f ? (float)pow (std::min (GAIN * m, 1.0), POWER) : -1.0f;
	}
	// (onto the land beside the water, two cells: the masks' finer levels have
	// water there, and the shares are read between the cells)
	for (int pass = 0; pass < 2; pass++) {
		f = sum;
		for (int y = M - 2; y < M + N + 2; y++)
			for (int x = M - 2; x < M + N + 2; x++) {
				if (f[(size_t)y * W + x] >= 0.0f) continue;
				float s = 0.0f; int n = 0;
				for (int j = -1; j <= 1; j++)
					for (int i = -1; i <= 1; i++) {
						float v = f[(size_t)(y + j) * W + x + i];
						if (v >= 0.0f) s += v, n++;
					}
				if (n) sum[(size_t)y * W + x] = s / n;
			}
	}
	b.s.resize ((size_t)N * N);
	for (int y = 0; y < N; y++)
		for (int x = 0; x < N; x++)
			b.s[(size_t)y * N + x] = (uint16_t)(std::clamp (sum[(size_t)(y + M) * W + x + M], 0.0f, 1.0f) * 65535.0f + 0.5f);
}

bool Shelter::Map (int grid, int row, int col, int n, uint16_t *out, bool wait)
{
	const int nr = Rows (grid), nc = 2 * nr;
	// (all the blocks first: those missing are all begun)
	std::map<uint64_t, BlockRef> have;
	bool all = true;
	const int r0 = std::clamp (row, 0, nr - 1), r1 = std::clamp (row + n - 1, 0, nr - 1);
	for (int bl = r0 / N; bl <= r1 / N; bl++)
		for (int c = (int)std::floor ((double)col / N); c <= (int)std::floor ((double)(col + n - 1) / N); c++) {
			int bc = (c % (nc / N) + nc / N) % (nc / N);
			BlockRef b = Get (grid, bl, bc, wait);
			if (!b) all = false;
			else have[Key (bl, bc)] = b;
		}
	if (!all) return false;
	for (int j = 0; j < n; j++) {
		int r = std::clamp (row + j, 0, nr - 1);
		for (int i = 0; i < n;) {
			int c = ((col + i) % nc + nc) % nc;
			int m = std::min (n - i, N - c % N);
			memcpy (out + (size_t)j * n + i, &have[Key (r / N, c / N)]->s[(size_t)(r % N) * N + c % N], m * sizeof (uint16_t));
			i += m;
		}
	}
	return true;
}

double Shelter::At (double lat, double lng)
{
	const int nr = Rows (0);
	double v = (PI_ / 2.0 - lat) / PI_ * nr - 0.5, u = (lng + PI_) / PI_ * nr - 0.5;
	int r = (int)std::floor (v), c = (int)std::floor (u);
	double fv = v - r, fu = u - c;
	uint16_t s[4];
	Map (0, r, c, 2, s, true);
	return ((s[0] * (1.0 - fu) + s[1] * fu) * (1.0 - fv) + (s[2] * (1.0 - fu) + s[3] * fu) * fv) / 65535.0;
}

void Shelter::Prefetch (double lat, double lng)
{
	const int nr = Rows (0);
	uint16_t s[4];
	Map (0, (int)std::floor ((PI_ / 2.0 - lat) / PI_ * nr - 0.5), (int)std::floor ((lng + PI_) / PI_ * nr - 0.5), 2, s, false);
}

} // namespace sea
