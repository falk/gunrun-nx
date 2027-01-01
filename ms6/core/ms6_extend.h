// Metal Slug 6, --wide only: scenery beyond the end of a level's picture, made on this PC from the level's own picture.
// A straight mirror shows (folds, writing that reads backwards); so only a narrow mirrored strip leads into pieces taken from further
// inside the same layer at (nearly) the same height. The pieces are chosen so that they fit the strip, the real art at the end and each
// other, and are joined along the line where they differ least. Three ways, the best one per place was picked by eye (styleOf).
// Everything works on the 2x2 texel cells of the pictures' own code books.
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>
#include <array>
#include <functional>
#include <algorithm>
#include <unordered_map>
#include <cfloat>
#include <cmath>
#include <map>
#include <memory>
#include <atomic>

namespace ms6ext
{
constexpr int EXT = 64;		// cells made beyond the end (128 texels; the margin shows at most 107)
constexpr int NEAR = 10;	// cells inside the end that a piece is compared with
constexpr int FADE = 40;	// cells over which the colour difference at the seam fades out
enum { LARGE, CLOSE, SOLID, ROCK, MIRROR, RIM };	// large pieces | closest fit: narrow strip, more heights, colour evened out at the seam | the same without holes, may repeat sooner
// MIRROR: simply turned over, where that does not show better than anything else
// RIM: the crater of Mission 5's landing: its rim runs up to the right and grows narrower
// ROCK: a wall too narrow to copy from at its own height: filled from the place where the same wall is widest
struct Cell { uint16_t t[4]; };	// (0,0) (0,1) (1,0) (1,1) as (x,y)
struct Look { float r, g, b, dx, dy; };
using Tile = std::function<const uint8_t *(int col, int row)>;	// 18432 byte picture or null

inline int tw(int v) { int r = 0; for (int b = 0; b < 7; b++) r |= ((v >> b) & 1) << (2 * b); return r; }

struct Maker
{
	int format = 1;	// of the texels, as in the texture word: 0 ARGB1555, 1 RGB565, 2 ARGB4444
	int style = LARGE, skip = 0;	// skip: cells at the very end that are not used (a line drawn there)
	bool holes = false;	// a picture that is not there is see-through
	float leave = 40.f;	// cost of each cell of the strip
	int LEAD = 14, BLOCK = 16, CAND = 40, SOFT = 6, dMin = EXT, dEnd = 1 << 30;
	int split = 0, lowMin = 0, lowMax = 0;	// from this line down only pieces that start lowMin to lowMax cells inwards; above it none that start further in than 590
	void setStyle(int s) { style = s; if (s) { LEAD = 6; BLOCK = 12; CAND = 48; SOFT = 5; } if (s == ROCK) LEAD = 12; if (s == SOLID) { dMin = 30; LEAD = 12; leave = 70.f; } }
	int inward(int d, int v) const { return d - 1 - v % d; }	// a piece shorter than the new part is repeated
	int H = 0, N = 0, side = 1;	// cells high; cells known inwards of the end
	std::vector<Cell> src;		// [y * N + u], u = cells inwards of the end
	std::vector<Look> look;
	const Cell& at(int u, int y) const { return src[y * N + u]; }
	const Look& lk(int u, int y) const { return look[y * N + u]; }
	void rgb(uint16_t v, float *o) const
	{
		if (format == 1) { o[0] = (v >> 11) * 8.f; o[1] = (v >> 5 & 63) * 4.f; o[2] = (v & 31) * 8.f; }
		else if (format == 0) { o[0] = (v >> 10 & 31) * 8.f; o[1] = (v >> 5 & 31) * 8.f; o[2] = (v & 31) * 8.f; if (!(v & 0x8000)) o[0] = o[1] = o[2] = -120.f; }
		else { const float a = (v >> 12) / 15.f; o[0] = (v >> 8 & 15) * 16 * a - 120 * (1 - a); o[1] = (v >> 4 & 15) * 16 * a - 120 * (1 - a); o[2] = (v & 15) * 16 * a - 120 * (1 - a); }
	}
	float diff(const Look& a, const Look& b)
	{
		const float r = a.r - b.r, g = a.g - b.g, c = a.b - b.b, x = a.dx - b.dx, y = a.dy - b.dy;
		return r * r + g * g + c * c + .5f * (x * x + y * y) + (style && (a.r < -60.f) != (b.r < -60.f) ? 20000.f : 0.f);
	}
	void put(int u, int y, const uint8_t *texels)
	{
		Cell& c = src[y * N + u];
		memcpy(c.t, texels, 8);
		float v[4][3]; for (int i = 0; i < 4; i++) rgb(c.t[i], v[i]);
		auto lum = [&](int i) { return v[i][0] * .3f + v[i][1] * .59f + v[i][2] * .11f; };
		look[y * N + u] = { (v[0][0] + v[1][0] + v[2][0] + v[3][0]) / 4, (v[0][1] + v[1][1] + v[2][1] + v[3][1]) / 4,
			(v[0][2] + v[1][2] + v[2][2] + v[3][2]) / 4, (lum(2) + lum(3) - lum(0) - lum(1)) / 2 * (side ? 1.f : -1.f), (lum(1) + lum(3) - lum(0) - lum(2)) / 2 };
	}
	// one picture of w x h cells, given cell by cell
	void load(int w, int h, int side_, const std::function<const uint8_t *(int x, int y)>& cell)
	{
		side = side_; N = w; H = h;
		src.resize(N * H); look.resize(N * H);
		for (int y = 0; y < H; y++)
			for (int u = 0; u < N; u++)
				put(u, y, cell(side ? w - 1 - u : u, y));
	}
	// end: first texel column (of the whole layer) outside the art on the right side, or the first inside it on the left; even
	bool load(const Tile& tile, int row0, int rows, int end, int side_, int maxCols)
	{
		side = side_; H = rows * 128;
		const int e = end / 2 + (side_ ? -skip : skip);
		int n = 0;
		for (; n < maxCols * 128; n++)	// whole columns of cells that exist in every row that is there at the end
		{
			const int x = side ? e - 1 - n : e + n;
			if (x < 0) break;
			if ((n == 0 || (side ? x % 128 == 127 : x % 128 == 0)))
			{
				bool all = true;
				for (int r = 0; r < rows; r++) all = all && tile(x / 128, row0 + r) != nullptr;
				if (!all && !holes) break;
			}
		}
		N = n;
		if (N < (style == ROCK ? EXT + NEAR + 6 : EXT + NEAR + 40)) return false;
		src.resize(N * H); look.resize(N * H);
		int tx[128]; for (int i = 0; i < 128; i++) tx[i] = tw(i);
		for (int r = 0; r < rows; r++)
			for (int u = 0; u < N; u++)
			{
				const int x = side ? e - 1 - u : e + u;
				const uint8_t *p = tile(x / 128, row0 + r);
				static const uint8_t none[8] = {};
				if (p == nullptr)
				{
					for (int y = 0; y < 128; y++) put(u, r * 128 + y, none);
					continue;
				}
				for (int y = 0; y < 128; y++)
				{
					const int k = p[2048 + tx[x % 128] * 2 + tx[y]];
					put(u, r * 128 + y, p + k * 8);
				}
			}
		return true;
	}
	// outward position v of the new part <- inward position d - 1 - v
	struct Pick { int d, dy; float c; };
	int srcY(int y, int dy) const { return std::min(std::max(y + dy, 0), H - 1); }
	std::vector<Pick> plan;	// one per block
	std::vector<int> rockY, rockU;	// [y * EXT + v]: the cell each new cell is copied from (ROCK)
	bool solveRock()
	{
		constexpr int W = EXT + 6, R = 12;	// cells across that must be solid; rows two pieces overlap
		int top = 0, rows = 0;
		for (int y = 0, from = 0; y <= H; y++)
		{
			bool solid = y < H;
			for (int u = 0; u < W && solid; u++) solid = lk(u, y).r > -30.f;
			if (solid) continue;
			if (y - from > rows) { rows = y - from; top = from; }
			from = y + 1;
		}
		if (rows < 60) return false;
		rockY.assign(H * EXT, 0); rockU.assign(H * EXT, 0);
		auto fill = [&](int y, int v, int row, int shift) { if (y >= 0 && y < H) { rockY[y * EXT + v] = row; rockU[y * EXT + v] = EXT - 1 - v + shift; } };
		int row = top, shift = 3;
		for (int y = 0; y < H;)
		{
			const int n = top + rows - row;	// rows left in this piece
			for (int i = 0; i < n; i++) for (int v = 0; v < EXT; v++) if (y + i >= R || y == 0 || i >= R) fill(y + i, v, row + i, shift);
			const int y1 = y + n - R;	// the next piece starts here
			if (y1 + R >= H) break;
			float least = FLT_MAX; int bs = top, bc = 0; std::vector<int> cut(EXT);
			for (int s = top; s < top + rows / 3; s++)
				for (int c = 0; c <= 6; c += 3)
				{	// the line of least difference across the overlap
					std::vector<float> cost(EXT * R); std::vector<int8_t> f(EXT * R);
					for (int v = 0; v < EXT; v++)
						for (int k = 0; k < R; k++)
						{
							float m = 0; int g = 0;
							if (v)
							{
								m = FLT_MAX;
								for (int o = -2; o <= 2; o++)
									if (k + o >= 0 && k + o < R && cost[(v - 1) * R + k + o] + std::abs(o) * 30.f < m) { m = cost[(v - 1) * R + k + o] + std::abs(o) * 30.f; g = o; }
							}
							cost[v * R + k] = m + diff(lk(EXT - 1 - v + shift, row + n - R + k), lk(EXT - 1 - v + c, s + k));
							f[v * R + k] = (int8_t)g;
						}
					int k = (int)(std::min_element(cost.end() - R, cost.end()) - (cost.end() - R));
					if (cost[(EXT - 1) * R + k] >= least) continue;
					least = cost[(EXT - 1) * R + k]; bs = s; bc = c;
					for (int v = EXT - 1; v >= 0; v--) { cut[v] = k; k += f[v * R + k]; }
				}
			for (int v = 0; v < EXT; v++) for (int k = cut[v]; k < R; k++) fill(y1 + k, v, bs + k, bc);
			// go on below the overlap
			y = y1 + R; row = bs + R; shift = bc;
			for (int i = 0; i < std::min(R, top + rows - row); i++) for (int v = 0; v < EXT; v++) fill(y + i, v, row + i, shift);
		}
		std::vector<float> c(H * LEAD); std::vector<int8_t> f(H * LEAD);
		for (int y = 0; y < H; y++)
			for (int o = 0; o < LEAD; o++)
			{
				float m = 0; int g = 0;
				if (y)
				{
					m = FLT_MAX;
					for (int k = -2; k <= 2; k++)
						if (o + k >= 0 && o + k < LEAD && c[(y - 1) * LEAD + o + k] + std::abs(k) * 30.f < m) { m = c[(y - 1) * LEAD + o + k] + std::abs(k) * 30.f; g = k; }
				}
				Look l = lk(o, y); l.dx = -l.dx;
				c[y * LEAD + o] = m + diff(l, lk(rockU[y * EXT + o], rockY[y * EXT + o])) + o * 25.f;
				f[y * LEAD + o] = (int8_t)g;
			}
		lead.assign(H, 0);
		int o = (int)(std::min_element(c.end() - LEAD, c.end()) - (c.end() - LEAD));
		for (int y = H - 1; y >= 0; y--) { lead[y] = o; o += f[y * LEAD + o]; }
		return true;
	}
	void solve()
	{
		const int B = (H + BLOCK - 1) / BLOCK, dMax = std::min(N - NEAR, dEnd);
		std::vector<std::vector<Pick>> cand(B);
		std::vector<std::vector<float>> all(B);
		static const int DY_LARGE[] = { 0, -2, 2, -4, 4 }, DY_CLOSE[] = { 0, -1, 1, -2, 2, -3, 3, -5, 5, -8, 8, -12, 12 };
		const int *DY = style ? DY_CLOSE : DY_LARGE, DYS = style ? 13 : 5;
		const int nd = dMax - dMin + 1;
		for (int b = 0; b < B; b++)
		{
			std::vector<Pick> v;
			for (int k = 0; k < DYS; k++)
				for (int d = dMin; d <= dMax; d++)
				{
					if (split && (b * BLOCK >= split ? d < lowMin || d > lowMax : d > 590)) { v.push_back({ d, DY[k], 1e9f }); continue; }
					if (style == LARGE)
					{
						float direct = 0, strip = 0;
						int n = 0;
						for (int y = b * BLOCK; y < std::min(H, (b + 1) * BLOCK); y++)
						{
							const int sy = srcY(y, DY[k]);
							for (int u = 0; u < 6; u++) direct += diff(lk(u, y), lk(d + u, sy));	// what lies inside the piece's start against the real art
							float best = FLT_MAX;	// the best place on this line to leave the mirrored strip
							for (int o = 0; o < LEAD; o++)
							{
								Look m = lk(o, y); m.dx = -m.dx;
								best = std::min(best, diff(m, lk(d - 1 - o, sy)) + (float)o * 25.f);
							}
							strip += best; n++;
						}
						const float near_ = d < 150 ? (150 - d) * 2.f : 0.f;	// a repeat close by is seen
						v.push_back({ d, DY[k], direct / (n * 6) * .35f + strip / n * 2.f + near_ + (DY[k] ? 60.f : 0.f) });
						continue;
					}
					float direct = 0, strip = 0, sr = 0, sg = 0, sb = 0;
					int n = 0;
					for (int y = std::max(0, b * BLOCK - 4); y < std::min(H, (b + 1) * BLOCK + 4); y++)
					{
						const int sy = srcY(y, DY[k]);
						static const float W[NEAR] = { 3.f, 2.5f, 2.f, 1.5f, 1.f, .8f, .6f, .5f, .4f, .3f };	// (sum 12.6)
						for (int u = 0; u < NEAR; u++)
						{
							const Look &p = lk(u, y), &q = lk(d + u, sy);
							direct += diff(p, q) * W[u];
							sr += (p.r - q.r) * W[u]; sg += (p.g - q.g) * W[u]; sb += (p.b - q.b) * W[u];
						}
						float best = FLT_MAX;	// the best place on this line to leave the strip
						for (int o = 0; o < LEAD; o++)
						{
							Look m = lk(o, y); m.dx = -m.dx;
							best = std::min(best, diff(m, lk(d - 1 - o, sy)) + (float)o * leave);
						}
						strip += best;
						n++;
					}
					// an even difference in colour is taken out at the seam: it counts for a third
					const float w = n * 12.6f, even = (sr * sr + sg * sg + sb * sb) / (w * w);
					const float near_ = d < 150 ? (150 - d) * (style == SOLID ? .5f : 2.f) : 0.f;	// a repeat close by is seen
					if (style == SOLID)	// holes where the real art has none
					{
						int holes = 0, solid = 0;
						for (int y = b * BLOCK; y < std::min(H, (b + 1) * BLOCK); y += 2)
							if (lk(0, y).r > -60.f)
								for (int u = 0; u < std::min(d, EXT); u += 3) { solid++; holes += lk(d - 1 - u, srcY(y, DY[k])).r < -60.f; }
						direct += w * (solid ? 9000.f * holes / solid : 0.f);
					}
					v.push_back({ d, DY[k], direct / w * .6f - even * .4f + strip / n + near_ + std::abs(DY[k]) * 20.f });
				}
			std::vector<float>& a = all[b];
			a.resize(nd * DYS);
			for (size_t i = 0; i < v.size(); i++) a[i] = v[i].c;
			std::vector<Pick> s = v;
			std::sort(s.begin(), s.end(), [](const Pick& x, const Pick& y) { return x.c < y.c; });
			for (const Pick& p : s)
			{
				bool close = false;
				for (const Pick& q : cand[b]) close = close || (std::abs(q.d - p.d) < 3 && q.dy == p.dy);
				if (!close) cand[b].push_back(p);
				if ((int)cand[b].size() >= CAND) break;
			}
		}
		// shifts that suit the whole height are candidates everywhere, so large pieces win over patchwork
		std::vector<float> sum(nd * DYS, 0.f);
		for (int b = 0; b < B; b++) for (int i = 0; i < nd * DYS; i++) sum[i] += std::min(all[b][i], 4000.f);
		std::vector<int> order(nd * DYS);
		for (int i = 0; i < nd * DYS; i++) order[i] = i;
		std::sort(order.begin(), order.end(), [&](int a, int b) { return sum[a] < sum[b]; });
		std::vector<int> best;
		for (int i : order)
		{
			bool close = false;
			for (int q : best) close = close || std::abs(q - i) < 3;
			if (!close) best.push_back(i);
			if (best.size() >= 12) break;
		}
		for (int b = 0; b < B; b++)
		{
			for (int i : best) cand[b].push_back({ dMin + i % nd, DY[i / nd], all[b][i] });
			const std::vector<Pick> own = cand[b];
			if (b + 1 < B) for (size_t i = 0; i < 12 && i < own.size(); i++) { const Pick& p = own[i]; int k = 0; while (DY[k] != p.dy) k++; cand[b + 1].push_back({ p.d, p.dy, 0.f }); }
		}
		for (int b = 0; b < B; b++)
			for (Pick& p : cand[b]) { int k = 0; while (DY[k] != p.dy) k++; p.c = all[b][k * nd + p.d - dMin]; }
		std::vector<std::vector<float>> cost(B); std::vector<std::vector<int>> from(B);
		for (int b = 0; b < B; b++)
		{
			cost[b].resize(cand[b].size()); from[b].assign(cand[b].size(), 0);
			for (size_t i = 0; i < cand[b].size(); i++)
			{
				const Pick& p = cand[b][i];
				float m = b ? FLT_MAX : 0.f;
				if (b)
					for (size_t j = 0; j < cand[b - 1].size(); j++)
					{
						const Pick& q = cand[b - 1][j];
						float c = cost[b - 1][j];
						if (c >= m) continue;
						if (q.d != p.d || q.dy != p.dy)
						{
							float s = 0;
							const int y0 = b * BLOCK;
							for (int v = 4; v < EXT; v += 2)
							{
								float l = FLT_MAX;
								for (int y = y0 - SOFT; y < y0 + SOFT; y += 2)
									l = std::min(l, diff(lk(inward(q.d, v), srcY(y, q.dy)), lk(inward(p.d, v), srcY(y, p.dy))));
								s += l;
							}
							c += s / ((EXT - 4) / 2) * 6.f + 40.f;
						}
						if (c < m) { m = c; from[b][i] = (int)j; }
					}
				cost[b][i] = m + p.c;
			}
		}
		plan.assign(B, {});
		int i = (int)(std::min_element(cost[B - 1].begin(), cost[B - 1].end()) - cost[B - 1].begin());
		for (int b = B - 1; b >= 0; b--) { plan[b] = cand[b][i]; i = from[b][i]; }
		// which block owns a cell near a block border: the line of least difference, column by column
		owner.assign(H * EXT, 0);
		for (int y = 0; y < H; y++) for (int v = 0; v < EXT; v++) owner[y * EXT + v] = (uint8_t)(y / BLOCK);
		for (int b = 1; b < B; b++)
		{
			const Pick &q = plan[b - 1], &p = plan[b];
			if (q.d == p.d && q.dy == p.dy) continue;
			const int R = SOFT * 2, y0 = b * BLOCK - SOFT;
			std::vector<float> c(EXT * R); std::vector<int8_t> f(EXT * R);
			for (int v = 0; v < EXT; v++)
				for (int r = 0; r < R; r++)
				{
					float m = 0; int g = 0;
					if (v)
					{
						m = FLT_MAX;
						for (int s = -2; s <= 2; s++)
							if (r + s >= 0 && r + s < R && c[(v - 1) * R + r + s] + std::abs(s) * 30.f < m) { m = c[(v - 1) * R + r + s] + std::abs(s) * 30.f; g = s; }
					}
					c[v * R + r] = m + diff(lk(inward(q.d, v), srcY(y0 + r, q.dy)), lk(inward(p.d, v), srcY(y0 + r, p.dy)));
					f[v * R + r] = (int8_t)g;
				}
			int r = (int)(std::min_element(c.end() - R, c.end()) - (c.end() - R));
			for (int v = EXT - 1; v >= 0; v--)
			{
				for (int k = 0; k < R; k++) if (y0 + k < H) owner[(y0 + k) * EXT + v] = (uint8_t)(k < r ? b - 1 : b);
				r += f[v * R + r];
			}
		}
		// where each line leaves the mirrored strip
		lead.assign(H, 0);
		std::vector<float> c(H * LEAD); std::vector<int8_t> f(H * LEAD);
		for (int y = 0; y < H; y++)
			for (int o = 0; o < LEAD; o++)
			{
				float m = 0; int g = 0;
				if (y)
				{
					m = FLT_MAX;
					for (int s = -2; s <= 2; s++)
						if (o + s >= 0 && o + s < LEAD && c[(y - 1) * LEAD + o + s] + std::abs(s) * 30.f < m) { m = c[(y - 1) * LEAD + o + s] + std::abs(s) * 30.f; g = s; }
				}
				const Pick& p = plan[owner[y * EXT + o]];
				Look l = lk(o, y); l.dx = -l.dx;
				c[y * LEAD + o] = m + diff(l, lk(p.d - 1 - o, srcY(y, p.dy))) + o * (style ? leave : 25.f);
				f[y * LEAD + o] = (int8_t)g;
			}
		int o = (int)(std::min_element(c.end() - LEAD, c.end()) - (c.end() - LEAD));
		for (int y = H - 1; y >= 0; y--) { lead[y] = o; o += f[y * LEAD + o]; }
		// the same where a short piece starts again: how many cells before its end
		again.assign(H, 0);
		if (style == SOLID)
		{
			std::fill(c.begin(), c.end(), 0.f);
			for (int y = 0; y < H; y++)
				for (int u = 0; u < NEAR; u++)
				{
					float m = 0; int g = 0;
					if (y)
					{
						m = FLT_MAX;
						for (int s = -2; s <= 2; s++)
							if (u + s >= 0 && u + s < NEAR && c[(y - 1) * LEAD + u + s] + std::abs(s) * 30.f < m) { m = c[(y - 1) * LEAD + u + s] + std::abs(s) * 30.f; g = s; }
					}
					const Pick& p = plan[owner[y * EXT + dMin]];
					c[y * LEAD + u] = m + diff(lk(u, srcY(y, p.dy)), lk(p.d + u, srcY(y, p.dy)));
					f[y * LEAD + u] = (int8_t)g;
				}
			int u = (int)(std::min_element(c.end() - LEAD, c.end() - LEAD + NEAR) - (c.end() - LEAD));
			for (int y = H - 1; y >= 0; y--) { again[y] = u; u += f[y * LEAD + u]; }
		}
		even();
	}
	void even()	// colour left over at the seam, line by line, evened out up and down
	{
		std::vector<std::array<float, 3>> raw(H);
		for (int y = 0; y < H; y++)
		{
			const Pick& p = plan[owner[y * EXT]];
			float t[3] = {};
			for (int u = 0; u < 6; u++)
			{
				const Look &a = lk(u, y), &q = lk(p.d + u, srcY(y, p.dy));
				if (std::min(a.r, q.r) < -5.f) continue;	// (see-through)
				t[0] += a.r - q.r; t[1] += a.g - q.g; t[2] += a.b - q.b;
			}
			for (int k = 0; k < 3; k++) raw[y][k] = std::min(std::max(t[k] / 6, -40.f), 40.f);
		}
		tint.assign(H, {});
		for (int y = 0; y < H; y++)
		{
			float w = 0;
			for (int o = -10; o <= 10; o++)
				if (y + o >= 0 && y + o < H)
				{
					const float g = std::exp(-o * o / 40.f);
					w += g;
					for (int k = 0; k < 3; k++) tint[y][k] += raw[y + o][k] * g;
				}
			for (int k = 0; k < 3; k++) tint[y][k] /= w;
		}
	}
	std::vector<std::array<float, 3>> tint;
	uint16_t tinted(uint16_t t, const std::array<float, 3>& c, float f) const
	{
		auto part = [&](int v, int max, float add) { return std::min(std::max((int)std::lround(v + add * f * max / 255.f), 0), max); };
		if (format == 1) return (uint16_t)(part(t >> 11, 31, c[0]) << 11 | part(t >> 5 & 63, 63, c[1]) << 5 | part(t & 31, 31, c[2]));
		if (format == 0) return t & 0x8000 ? (uint16_t)(0x8000 | part(t >> 10 & 31, 31, c[0]) << 10 | part(t >> 5 & 31, 31, c[1]) << 5 | part(t & 31, 31, c[2])) : t;
		return t >> 12 ? (uint16_t)((t & 0xf000) | part(t >> 8 & 15, 15, c[0]) << 8 | part(t >> 4 & 15, 15, c[1]) << 4 | part(t & 15, 15, c[2])) : t;
	}
	std::vector<int> lead, again;
	std::vector<uint8_t> owner;
	std::shared_ptr<Maker> back;	// this layer is only the front of the same thing in another layer (ARGB1555): that layer's new part, where the front reaches the end
	int backRow = 0, rimRow = 0, arch = 0, cloud = 0;	// arch: down to this line what is there is simply turned over
	Cell made(int v, int y) const	// v cells outwards of the end
	{
		if (back)
		{
			Cell c {};
			if (lk(0, y).r > -60.f)
			{
				c = back->made(v, y + backRow * 128);
				for (uint16_t& t : c.t) t = t & 0x8000 ? (uint16_t)(0xf000 | (t >> 11 & 15) << 8 | (t >> 6 & 15) << 4 | (t >> 1 & 15)) : 0;
			}
			return c;
		}
		if (style == RIM)
		{
			const int a = y + rimRow * 128, top = 150 + v / 5 + v * v * 37 % 11 / 3, foot = 242 - v * 3 / 4, down = v * 16 / 10;	// lines from row 10 on: the rim is between top and foot
			if (a < top && (rimRow || a < 64)) return {};
			// turned over, but its lines keep their way
			const int from = a < top ? 65 + std::abs(a - v * 9 / 10 - 65) : a <= foot ? a + down : a + down * (320 - a) / (320 - foot);
			int u = v;
			if (a > foot && from > 278) return at(75 - (v < 28 ? v : std::abs(56 - v)), std::min(from - rimRow * 128, H - 1));	// plain sand instead of a stone
			if (a >= top && a <= foot)
			{
				const int wide = from < 178 ? 7 : 7 + (from - 178) / 2;	// (the rim there: beside it is the hollow)
				u = v % (2 * wide); if (u > wide) u = 2 * wide - u;
			}
			const Cell& m = at(u, std::min(from - rimRow * 128, H - 1));
			return { { m.t[2], m.t[3], m.t[0], m.t[1] } };
		}
		if (cloud && y >= cloud && y < cloud + 128)
		{	// a cloud the end cuts through: the rest of it is wider and hangs lower
			const Cell& m = at(v * 5 / 8, y - v / 6);
			return { { m.t[2], m.t[3], m.t[0], m.t[1] } };
		}
		if (style == MIRROR || v < lead[y])
		{
			const Cell& m = at(v, y);
			return { { m.t[2], m.t[3], m.t[0], m.t[1] } };
		}
		if (style == ROCK) return at(rockU[y * EXT + v], rockY[y * EXT + v]);
		const Pick& p = plan[owner[y * EXT + v]];
		int in = p.d - 1 - v;	// cells inwards of the end; below 0 the piece starts again
		while (in < again[y])
			in += p.d;
		Cell c = at(in, srcY(y, p.dy));
		const int since = p.d - 1 - in;	// (below 0: it starts early)
		if (style && since < FADE)
			for (uint16_t& t : c.t) t = tinted(t, tint[y], std::min(1.f, 1.f - (float)since / FADE));
		if (y < arch && v < 40 && lk(v, y).r > -60.f)
			for (int i = 0; i < 4; i++)
			{	// turned over; its last lines lead over to what is below
				const uint16_t m = at(v, y).t[i ^ 2];
				float a[3], b[3];
				rgb(m, a); rgb(c.t[i], b);
				c.t[i] = b[0] < -60.f ? m : tinted(m, { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, std::max(0.f, 1.f - (arch - y) / 14.f));
			}
		return c;
	}
	// one 256x256 picture (code book + index) for a row: the new part is its left half on the right side, its right half on the left
	std::vector<uint8_t> picture(int row) const
	{
		struct Seen { Cell c; int n; };
		std::vector<Seen> set; std::unordered_map<uint64_t, int> find; std::vector<int> which(128 * EXT);
		for (int y = 0; y < 128; y++)
			for (int v = 0; v < EXT; v++)
			{
				const Cell c = made(v, std::min(row * 128 + y, H - 1));
				uint64_t k; memcpy(&k, c.t, 8);
				auto i = find.emplace(k, (int)set.size());
				if (i.second) set.push_back({ c, 0 });
				set[i.first->second].n++; which[y * EXT + v] = i.first->second;
			}
		std::vector<int> code(set.size());
		std::vector<Cell> book;
		if (set.size() <= 256)
			for (size_t i = 0; i < set.size(); i++) { code[i] = (int)i; book.push_back(set[i].c); }
		else
		{	// too many: the most used ones stand, the others go to their nearest (a few rounds)
			std::vector<std::array<float, 12>> f(set.size());
			for (size_t i = 0; i < set.size(); i++) for (int t = 0; t < 4; t++) rgb(set[i].c.t[t], &f[i][t * 3]);
			auto dist = [&](size_t a, size_t b) { float s = 0; for (int k = 0; k < 12; k++) { const float d = f[a][k] - f[b][k]; s += d * d; } return s; };
			std::vector<size_t> centre; std::vector<float> d(set.size(), FLT_MAX);
			size_t next = 0;
			for (size_t i = 1; i < set.size(); i++) if (set[i].n > set[next].n) next = i;
			while (centre.size() < 256)
			{	// farthest weighted cell next
				const size_t cur = next; centre.push_back(cur); float m = -1;
				for (size_t i = 0; i < set.size(); i++)
				{
					const float e = dist(i, cur);
					if (e < d[i]) { d[i] = e; code[i] = (int)centre.size() - 1; }
					if (d[i] * set[i].n > m) { m = d[i] * set[i].n; next = i; }
				}
			}
			for (size_t c : centre) book.push_back(set[c].c);
		}
		std::vector<uint8_t> out(18432, 0);
		memcpy(out.data(), book.data(), book.size() * 8);
		for (int y = 0; y < 128; y++)
			for (int v = 0; v < EXT; v++)
				out[2048 + tw(side ? v : 127 - v) * 2 + tw(y)] = (uint8_t)code[which[y * EXT + v]];
		return out;
	}
};

// --- the ends of a level's pictures
struct Beyond { int layer, side, row0, rows, end; std::vector<std::vector<uint8_t>> pics; int lines = 256, from = 0; bool inner = false; };	// end: texel column of the layer; lines of the last row, first line of the first; inner: not the end of the map; no pics: nothing goes on here
// where each stage's picture file is on the cartridge
inline uint32_t levelFile(int stage)
{
	static const uint32_t at[] = { 0x4C0D800, 0x4F4A000, 0x50F1000, 0x51FC800, 0x5257800, 0x5348000, 0, 0x5594000, 0, 0x572B800, 0x5A3C000, 0x5B30800, 0x5C2E000,
			0x5EC9000, 0x5F24000, 0x618B000, 0x6408800, 0x668A800, 0x6720800, 0x683B000, 0x691E000, 0x6B60800, 0x6D17000, 0x6E93000 };
	return stage >= 0 && stage < (int)std::size(at) ? at[stage] : 0;
}
constexpr uint32_t GRASS = 0x7638800;	// on the cartridge: the moving grass at the front of stage 0, 8 pictures of 8 tiles
// Which way suits which place, picked by eye: stage, layer, side, first row
inline int styleOf(int stage, int layer, int side, int row)
{
	static const struct { int8_t stage, layer, side, row, style; } S[] = {
		{ 0, 2, 0, 2, CLOSE }, { 0, 0, 0, 0, MIRROR }, { 14, 0, 0, 0, MIRROR }, { 18, 1, 1, 10, RIM }, { 18, 2, 1, 11, RIM }, { 1, 1, 1, 0, CLOSE }, { 1, 1, 1, 2, CLOSE }, { 1, 0, 0, 2, CLOSE }, { 1, 2, 1, 5, SOLID }, { 2, 0, 1, 0, CLOSE }, { 3, 0, 1, 0, CLOSE }, { 4, 1, 1, 0, SOLID },
		{ 10, 0, 1, 0, CLOSE }, { 14, 0, 1, 0, CLOSE }, { 15, 0, -1, 0, MIRROR }, { 16, 0, -1, 0, CLOSE }, { 17, 0, -1, 0, MIRROR },
		{ 20, 2, -1, 0, ROCK }, { 21, 0, 1, 0, CLOSE }, { 22, 0, 1, 0, CLOSE }, { 22, 1, 0, 5, CLOSE }, { 23, 1, 1, 0, SOLID }, { 23, 1, 0, 0, MIRROR } };
	for (const auto& s : S)
		if (s.stage == stage && s.layer == layer && (s.side < 0 || s.side == side) && s.row == row)
			return s.style;
	return LARGE;
}
struct LevelLayer { int width, height; std::vector<int> map; };
inline void makeBeyond(int stage, std::function<uint16_t(uint32_t)> romWord, uint32_t file, std::vector<LevelLayer> layers, std::vector<Beyond> *out, const std::atomic<bool> *stop = nullptr)
{
	auto word = [&](uint32_t a) { return (uint32_t)romWord(a) | (uint32_t)romWord(a + 2) << 16; };
	if (word(file) != 0x00534641)
		return;
	const int count = (int)word(file + 4);
	std::map<int, std::vector<uint8_t>> have;
	std::shared_ptr<Maker> house;	// stage 4
	for (int l = 0; l < (int)layers.size(); l++)
	{
		const LevelLayer& m = layers[l];
		auto cell = [&](int c, int r) { return c < 0 || r < 0 || c >= m.width || r >= m.height ? -1 : m.map[r + c * m.height]; };
		auto tile = [&](int c, int r) -> const uint8_t * {
			const int id = cell(c, r);
			if (id < 0 || id >= count)
				return nullptr;
			auto it = have.find(id);
			if (it == have.end())
			{
				std::vector<uint8_t> d;
				if (word(file + 8 + id * 8 + 4) == 18432)
				{
					d.resize(18432);
					const uint32_t o = file + word(file + 8 + id * 8);
					for (uint32_t i = 0; i < 18432; i += 2) { const uint16_t w = romWord(o + i); memcpy(&d[i], &w, 2); }
				}
				it = have.emplace(id, std::move(d)).first;
			}
			return it->second.empty() ? nullptr : it->second.data();
		};
		// flat columns at a tile's outer side
		auto flat = [&](const uint8_t *p, int side) {
			const uint16_t *book = (const uint16_t *)p;
			int n = 0;
			for (; n < 256; n++)
			{
				const int x = side ? 255 - n : n, tx = tw(x >> 1) * 2;
				const uint16_t first = book[p[2048 + tx] * 4 + (x & 1) * 2];
				bool same = true;
				for (int y = 0; y < 256 && same; y++)
					same = book[p[2048 + tx + tw(y >> 1)] * 4 + (x & 1) * 2 + (y & 1)] == first;
				if (!same)
					break;
			}
			return n;
		};
		// columns there that are see-through from top to bottom, whatever their hidden colours are
		auto clear = [&](const uint8_t *p, int side) {
			const uint16_t *book = (const uint16_t *)p;
			for (int n = 0; n < 256; n++)
			{
				const int x = side ? 255 - n : n, tx = tw(x >> 1) * 2;
				for (int y = 0; y < 256; y++)
				{
					const uint16_t t = book[p[2048 + tx + tw(y >> 1)] * 4 + (x & 1) * 2 + (y & 1)];
					if (l == 0 || (l == 1 ? t >> 15 : t >> 12))
						return n;
				}
			}
			return 256;
		};
		for (int side = 0; side < 2; side++)
		{
			std::vector<int> lastCol(m.height, -1), fill(m.height, 0), end(m.height, -1);
			for (int r = 0; r < m.height; r++)
			{
				for (int i = 0; i < m.width && lastCol[r] < 0; i++)
					if (tile(side ? m.width - 1 - i : i, r) != nullptr)
						lastCol[r] = side ? m.width - 1 - i : i;
				if (lastCol[r] >= 0)
					fill[r] = flat(tile(lastCol[r], r), side);
			}
			for (int r = 0; r < m.height; r++)
			{
				const int c = lastCol[r];
				if (c < 0)
					continue;
				std::map<int, int> votes;	// the rows that end in the same column share one end
				for (int o = 0; o < m.height; o++)
					if (lastCol[o] == c && fill[o] % 16 == 0 && fill[o] > 0 && fill[o] < 256)
						votes[fill[o]]++;
				int f = 0, n = 0;
				for (auto& v : votes)
					if (v.second > n) { n = v.second; f = v.first; }
				if (fill[r] < f && clear(tile(c, r), side) != f)	// (stage 1: two hidden colours in turn, so not flat)
					f = 0;
				end[r] = side ? (c + 1) * 256 - f : c * 256 + f;
				if (stage == 18)
					end[r] = side ? (c >= 4 ? 1342 : l == 0 && r < 5 ? 680 : 704) : 32;
			}
			// The art's outermost column or two can be a light or dark line that belongs to nothing beside it. (Turned over it would be twice as wide.)
			auto lined = [&](int r) {
				const uint8_t *p = tile((side ? end[r] - 1 : end[r]) / 256, r);
				if (p == nullptr || stage == 18 || stage == 23)
					return false;
				float step[11] = {};
				for (int k = 0; k < 11; k++)
					for (int y = 0; y < 256; y += 2)
					{
						float c[2][3];
						for (int i = 0; i < 2; i++)
						{
							const int x = (side ? end[r] - 1 - k - i : end[r] + k + i) & 255;
							uint16_t t;
							memcpy(&t, p + p[2048 + tw(x >> 1) * 2 + tw(y >> 1)] * 8 + (x & 1) * 4, 2);
							Maker m; m.format = l == 0 ? 1 : l == 1 ? 0 : 2;
							m.rgb(t, c[i]);
						}
						for (int i = 0; i < 3; i++)
							step[k] += std::abs(c[0][i] - c[1][i]) / 128;
					}
				float usual[7];
				std::copy(step + 4, step + 11, usual);
				std::sort(usual, usual + 7);
				return std::max(step[0], step[1]) > 2.2f * usual[3] + 12.f;
			};
			auto make = [&](int r, int n, int lines = 256, int from = 0, int inner = 0) {	// inner: an end in the middle of the level
				if (stop != nullptr && *stop) return true;
				int at = inner ? inner : end[r];
				for (int i = 0; i < n && !inner; i++)
					if (lined(r + i)) { at += side ? -2 : 2; break; }
				if (stage == 5 && l == 1 && !side && r == 1) at = 4;	// (a post)
				if (stage == 3 && !side && l == 0) at += 4;	// (its outermost columns show twice)
				if (stage == 14 && !side && at < 256) at = 10;	// (half a joint of the bridge, half a wisp of cloud)
				Maker k;
				k.format = l == 0 ? 1 : l == 1 ? 0 : 2;
				k.setStyle(styleOf(stage, l, side, r));
				k.holes = stage == 4 && l >= 1 && side;	// (the house's rows belong together)
				if (l == 0 && stage == 18) k.LEAD = 30;	// (clouds)
				if (l == 0 && stage == 18 && side && r <= 7 && r + n > 7) k.cloud = (7 - r) * 128;
				if (stage == 0 && l == 2) k.LEAD = 2;	// (grass that leans to one side)
				int cols = k.style || stage == 21 || stage == 23 ? 5 : 3;
				if (stage == 21 && l == 0 && side)
				{	// the slope at the end goes on as the ledge of the same height further back (texels 3010 to 3050 of the layer)
					cols = 10; k.split = 204; k.lowMin = 1060; k.lowMax = k.dEnd = 1100;
				}
				if (inner) cols = 2;
				if (!k.load(tile, r, n, at, side, cols))
					return false;
				if (stage == 4 && l == 1 && side && r == 0 && n >= 3) { k.solve(); house = std::make_shared<Maker>(k); }
				else if (stage == 4 && l == 2 && side && house) { k.back = house; k.backRow = r; }
				else if (k.style == ROCK) { if (!k.solveRock()) return false; }
				else if (k.style < MIRROR) k.solve();
				k.rimRow = r - 10;
				if (stage == 22 && l == 1 && !side) k.arch = 104;	// (a rope that would end in the air)
				Beyond b { l, side, r, n, at, {}, lines, from, inner != 0 };
				for (int i = 0; i < n; i++)
					b.pics.push_back(k.picture(i));
				if (stage == 0 && l == 2 && !side && r == 2 && n == 1)
				{	// this grass moves: the game shows 8 pictures of each tile in turn. The same pieces, taken from each of them
					std::vector<std::vector<uint8_t>> moved(8, std::vector<uint8_t>(18432));
					for (int turn = 0; turn < 8; turn++)
					{
						for (int c = 0; c < 8; c++)
							for (uint32_t i = 0; i < 18432; i += 2) { const uint16_t w = romWord(GRASS + (turn * 8 + c) * 18432 + i); memcpy(&moved[c][i], &w, 2); }
						if (turn == 0 && memcmp(moved[0].data(), tile(0, r), 18432) != 0)
							break;	// (not where it should be)
						if (turn && k.load([&](int c, int) { return c >= 0 && c < 8 ? moved[c].data() : nullptr; }, r, n, at, side, cols))
						{	// (a light wave runs through the grass)
							k.even();
							b.pics.push_back(k.picture(0));
						}
					}
				}
				out->push_back(std::move(b));
				return true;
			};
			if (stage == 9 && l == 0 && !side && m.height > 6 && end[0] == 4480)
			{	// the scaffold: the camera climbs beside black parts of the level's own pictures. Its left side above the street, and further on the way down again
				make(0, 3, 96);
				end[0] = end[1] = -1;
				make(2, 5, 256, 192, 5504);
			}
			if (stage == 9 && l == 0 && side && m.height > 4)
				make(2, 3, 128, 192, 5184);	// its right side below the top
			if (stage == 9 && l == 0 && side && m.height > 4 && end[0] == 6464)
			{	// the building ends here in the first 160 lines of row 4 too; below them the street goes on to the end of the level
				make(0, 5, 160);
				end[0] = end[1] = end[2] = end[3] = -1;
			}
			// A row that ends further in than others of its layer: where the art's own last column is see-through, the art is over there (open sky)
			auto over = [&](int r) {
				for (int o = 0; o < m.height; o++)
					if (l > 0 && end[o] >= 0 && (side ? end[o] > end[r] : end[o] < end[r]))
					{
						const int x = side ? end[r] - 1 : end[r];
						const uint8_t *p = tile(x / 256, r);
						for (int y = 0; p != nullptr && y < 256; y++)
						{
							uint16_t t;
							memcpy(&t, p + p[2048 + tw(x % 256 >> 1) * 2 + tw(y >> 1)] * 8 + (x % 2 * 2 + y % 2) * 2, 2);
							if (l == 1 ? t >> 15 : t >> 14)
								return false;
						}
						return p != nullptr;
					}
				return false;
			};
			for (int r = 0; r < m.height;)
			{
				int n = 1;
				if (end[r] >= 0 && over(r))
				{
					out->push_back({ l, side, r, 1, end[r], {} });
					r++;
					continue;
				}
				if (end[r] >= 0)
				{
					while (r + n < m.height && end[r + n] == end[r] && !over(r + n))
						n++;
					if (!make(r, n) && n > 1)
						for (int i = 0; i < n; i++)
							make(r + i, 1);
				}
				r += n;
			}
		}
	}
}
}
