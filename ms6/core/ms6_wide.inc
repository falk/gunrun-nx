// Metal Slug 6, --wide only: background tiles in the side margins.
//
// The game draws three background layers from 256x256 tiles kept in a ring of 5 columns x 4 rows per
// layer (1280 px, loaded ahead of the 640 px screen). It puts a tile in the frame's quad list
// (8C6E5300 count, 8C6E5304 texture slots, 8C6E54E4 corners) when one corner is inside 640x480.
// Here, after the game's own test said "not visible", a tile that touches the wide margin is added to
// that list too; where the level's map ends, the last tile is continued mirrored (it is already in
// video memory). Drawing what was added costs no guest time, so the game runs exactly as in 4:3.
//
// Same for sprites: every sprite is cut into pieces of 32x32 or less, and 8C0D08F2 drops a piece with all
// corners outside 640x480 from its list (8C3869D8, count 8C3BB9DE). Pieces in the margin are kept. The
// objects themselves (where they are, when they act or leave) are never looked at or changed.
// And for animated scenery (9 records at 8C408410, 5 texture slots at 8C4083AC, quads at 8C6E81E4).
#include "ms6_extend.h"
#include "ms6_menu.h"
#include "ms6_half.h"
Ms6Half ms6half;
extern "C" { MS6_SHOW int ms6_box_on = getenv("MS6_BOXON") != nullptr; }	// the player's row Hit boxes: the boxes of the last step, for the frontend to draw
struct Ms6Box { int kind, x0, y0, x1, y1; };	// 0 player, 1 enemy attack, 2 enemy (or anything else that can be shot), 3 player attack, 4 item; in dots of the 4:3 picture
extern "C" { MS6_SHOW Ms6Box ms6_box[256]; MS6_SHOW int ms6_box_count; }
extern "C" { MS6_SHOW void ms6_half(int on, void (*show)()) { static const int same = getenv("MS6_HALFSAME") != nullptr; ms6half.on = on != 0; ms6half.show = show; ms6half.force = same; } }
#include "hw/naomi/awcartridge.h"
#include "hw/pvr/pvr_mem.h"
#include <xxhash.h>
#include <thread>
#include <atomic>
#include <chrono>
#ifdef _WIN32
extern "C" __declspec(dllimport) void *__stdcall GetCurrentThread();
extern "C" __declspec(dllimport) int __stdcall SetThreadPriority(void *, int);
#endif
#include <map>
#include <set>
int ms6_wide_width();	// aot_boot.cpp
namespace ms6wide
{
// The wide picture's width: 854 (16:9) or 768 (16:10), said by the host (MS6_WIDTH). All that depends on it comes from here
static int side() { static const int s = (ms6_wide_width() - 640 + 3) / 4; return s; }	// more at each side, in the game's own 320 wide units: 54 or 32
static const float MARGIN_L = -(ms6_wide_width() - 640) / 2.f, MARGIN_R = 640.f - MARGIN_L;	// -107..747 or -64..704
constexpr u32 LIST_COUNT = 0x8C6E5300, LIST_SLOT = 0x8C6E5304, LIST_QUAD = 0x8C6E54E4;
constexpr int LIST_MAX = 120, ADDED_MAX = 110;
constexpr u32 STAGE = 0x8C3FB922;	// u16

bool on;			// widescreen active
bool freeRun;		// the block about to run belongs to an added tile: no guest cycles
bool added[LIST_MAX];
int borrowed[LIST_MAX];		// list entry -> spare picture + 1
bool beyondMap[LIST_MAX];	// art made for the place beyond the map's end
bool addedPiece[2048];	// sprite pieces, by record number
u32 slotKeep; bool slotSwapped;	// texture slot counter of the sprite drawing loop
int extraSlot, ownPieces;	// ownPieces: the game's own pieces drawn so far in this frame
u32 turnKeep = ~0u, drawnKeep;
struct Edge { bool l, r; float lx, rx; } edge[3];	// where each layer's map ends on the screen
struct Again { int slot, side, pic; };	// pic: spare picture + 1; 0: the slot's own mirrored; -1: the slot's own once more, -2: the same mirrored, fading out over that
Again again[16]; int againN; bool replay; int replaySlot; u32 replayPtr; u32 replayKeep[24];
u32 freeTaBytes, taMark;	// display list bytes of added tiles in this frame

struct Vtx { float x, y, z, u, v; u32 col; };
static_assert(sizeof(Vtx) == 24, "game vertex");

static inline u32 rd32(u32 a) { u32 v; memcpy(&v, &mem_b[a & RAM_MASK], 4); return v; }
static inline u16 rd16(u32 a) { u16 v; memcpy(&v, &mem_b[a & RAM_MASK], 2); return v; }

static bool log()
{
	static const bool l = getenv("MS6_WIDELOG") != nullptr;
	return l;
}

static void append(u32 slot, const Vtx *q)
{
	const int n = (int)rd32(LIST_COUNT);
	if (n < 0 || n >= ADDED_MAX)
		return;
	WriteMem32(LIST_SLOT + n * 4, slot);
	const u32 *w = (const u32 *)q;
	for (int i = 0; i < 24; i++)
		WriteMem32(LIST_QUAD + n * 96 + i * 4, w[i]);
	WriteMem32(LIST_COUNT, n + 1);
	added[n] = true;
	borrowed[n] = 0;
	beyondMap[n] = false;
}

static bool touchesMargin(const Vtx *q);
static void startBeyond();
static const std::vector<u8> *pictureOf(int id);
static void newPictures(int stage);
static void mirror(u32 slot, const Vtx *q, int side);

// When the camera zooms out, the game's 5 columns of loaded tiles can end before the margin does. The next
// tile of the map was on the screen earlier: its picture is kept here and drawn from a free piece of video memory
// (inside the area the game sets aside for the graphics chip's own lists, which this renderer never writes).
constexpr u32 TILE_BYTES = 0x4800, SPARE_VRAM = 0x120000;
constexpr int SPARE_MAX = 32;	// (16 ran out in the shaft of stage 20, sooner still at 60fps, which also needs the tiles just outside the picture)
std::unordered_map<int, std::vector<u8>> pictures;
int pictureStage = -1;
struct Spare { int id; u32 used; } spare[SPARE_MAX];
u32 clockNow, patchedAt, patchedWas;
struct RowEnd { bool any; int col; u32 slot; Vtx q[4]; };
struct LayerEnds { int layer, width, height; bool loops; u32 map; RowEnd row[2][8]; } ends;

static int grassTurn;	// which of its 8 pictures stage 0's front grass shows
static void keepPicture(Sh4Context *ctx)	// 8C011D4C: a texture is sent to video memory
{
	const u32 slot = ctx->r[4];
	if (rd32(rd32(0x8C365440) + 40) != 0x8C406110 || slot >= 60 || ctx->r[7] != TILE_BYTES)
		return;
	if (slot >= 40 && ctx->r[5] >= 0x8C551300 && ctx->r[5] < 0x8C551300 + 64 * TILE_BYTES)
		grassTurn = (ctx->r[5] - 0x8C551300) / (8 * TILE_BYTES);
	const int stage = rd16(STAGE), id = (int)rd32(0x8C406AB4 + slot * 4);
	startBeyond();
	if (stage != pictureStage)
	{
		if (log())
			printf("WSPARE stage %d lists %x-%x %x-%x\n", stage, TA_OL_BASE, TA_OL_LIMIT, TA_ISP_BASE, TA_ISP_LIMIT);
		newPictures(stage);
	}
	if (id < 0 || pictures.size() > 1500 || pictures.count(id))
		return;
	const u8 *src = &mem_b[ctx->r[5] & RAM_MASK];
	pictures.emplace(id, std::vector<u8>(src, src + TILE_BYTES));
}
// Many levels end in the middle of their last tile; the rest of that tile is one flat colour. How many of the 256 columns
// at the right are such filler: 0 unless it is a clean cut (a multiple of 16), otherwise the tile's art really ends there.
static int fillerColumns(int id, int side = 1)
{
	static std::unordered_map<int, int> known;
	static int knownStage = -1;
	if (knownStage != pictureStage)
	{
		known.clear();
		knownStage = pictureStage;
	}
	const int key = id * 2 + side;
	auto k = known.find(key);
	if (k != known.end())
		return k->second;
	const std::vector<u8> *pic = pictureOf(id);
	if (pic == nullptr)
		return 0;
	const u16 *book = (const u16 *)pic->data();
	const u8 *index = pic->data() + 2048;
	auto twiddle = [](int v) { int r = 0; for (int b = 0; b < 7; b++) r |= ((v >> b) & 1) << (2 * b); return r; };
	int n = 0;
	for (; n < 256; n++)
	{
		const int x = side ? 255 - n : n, tx = twiddle(x >> 1) * 2;
		const u16 *first = book + index[tx] * 4 + (x & 1) * 2;
		bool flat = true;
		for (int y = 0; y < 256 && flat; y++)
			flat = book[index[tx + twiddle(y >> 1)] * 4 + (x & 1) * 2 + (y & 1)] == *first;
		if (!flat)
			break;
	}
	return known[key] = n < 256 && n % 16 == 0 ? n : 0;
}

// --- Art beyond the ends of a level's pictures --------------------------------------------
// Made on a second thread, from the level's own pictures on the player's cartridge (ms6_extend.h).
using ms6ext::Beyond;
using ms6ext::LevelLayer;
// The art of every stage is made once, from the start of the program on, on a slow second thread: a level never waits for it, unless
// it is reached within the first seconds.
struct StageArt { std::vector<Beyond> parts; std::atomic<int> state { 0 }; std::vector<LevelLayer> layers; };	// 0 to do, 1 being made, 2 ready
constexpr int STAGES = 24;
static StageArt stageArt[STAGES];
static std::thread artThread;
static std::atomic<bool> artStop { false };
static std::atomic<int> artNext { -1 };
static bool artStarted;
static AWCartridge *artCart;
struct { int stage = -1; } beyond;
constexpr int BEYOND_KEY = 1 << 21;
static void makeArt(int stage)
{
	StageArt& a = stageArt[stage];
	int todo = 0;
	if (!a.state.compare_exchange_strong(todo, 1))
		return;
	if (ms6ext::levelFile(stage) != 0)
		ms6ext::makeBeyond(stage, [](uint32_t at) { return artCart->romWord(at); }, ms6ext::levelFile(stage), a.layers, &a.parts, &artStop);
	if (artStop)
		a.parts.clear();	// (not finished: made again later)
	a.state = artStop ? 0 : 2;
}
static void prepareArt()
{
	if (artStarted || rd32(0x8C31F574) >> 24 != 0x8C)	// (the program is not in memory yet)
		return;
	artCart = dynamic_cast<AWCartridge *>(CurrentCartridge);
	if (artCart == nullptr)
		return;
	artStarted = true;
	for (int stage = 0; stage < STAGES; stage++)
	{
		std::vector<LevelLayer>& layers = stageArt[stage].layers;
		layers.assign(3, {});
		for (int l = 0; l < 3; l++)
		{
			const u32 map = rd32(0x8C31F574 + stage * 16 + l * 4);
			LevelLayer& m = layers[l];
			m.width = (int)rd32(0x8C31F7B4 + stage * 32 + l * 8); m.height = (int)rd32(0x8C31F7B8 + stage * 32 + l * 8);
			if (map >> 24 != 0x8C || m.width < 2 || m.width > 64 || m.height < 1 || m.height > 16)
				m.width = m.height = 0;
			for (int i = 0; i < m.width * m.height; i++)
				m.map.push_back((int)rd32(map + i * 4));
		}
	}
	artThread = std::thread([]() {
#ifdef _WIN32
		SetThreadPriority(GetCurrentThread(), -1);	// below normal
#endif
		for (int stage = 0; stage < STAGES && !artStop; stage++)
		{
			const int first = artNext.exchange(-1);
			if (first >= 0)
				makeArt(first);
			if (!artStop)
				makeArt(stage);
		}
	});
}
static void pauseArt()	// a reset takes the cartridge away and puts it back: nobody may read it meanwhile. The art already made stays
{
	artStop = true;
	if (artThread.joinable())
		artThread.join();
	artCart = nullptr;
	artStarted = false;
	artStop = false;
	artNext = -1;
}
static void stopArt()	// before the cartridge goes
{
	artStop = true;
	if (artThread.joinable())
		artThread.join();
	for (StageArt& a : stageArt)
	{
		a.parts.clear();
		a.state = 0;
	}
	beyond.stage = -1;
	artStarted = false;
	artStop = false;
}
static void startBeyond()
{
	const int stage = rd16(STAGE);
	if (stage == beyond.stage)
		return;
	prepareArt();
	if (!artStarted)	// too early after a start or a reset: asked again
		return;
	beyond.stage = stage;
	if (stage >= 0 && stage < STAGES && stageArt[stage].state == 0)
		artNext = stage;
}
static void newPictures(int stage)
{
	pictures.clear();
	for (Spare& s : spare)
		s = { -1, 0 };
	pictureStage = stage;
}
// A picture of this stage: as the game sent it to video memory, or (after a save was loaded it sends none it already has) from the cartridge
static const std::vector<u8> *pictureOf(int id)
{
	const int stage = rd16(STAGE);
	startBeyond();
	if (stage != pictureStage)
		newPictures(stage);
	auto it = pictures.find(id);
	if (it != pictures.end())
		return &it->second;
	const u32 file = ms6ext::levelFile(stage);
	if (id < 0 || file == 0 || artCart == nullptr || !artStarted || pictures.size() > 1500)
		return nullptr;
	auto word = [&](u32 a) { return (u32)artCart->romWord(a) | (u32)artCart->romWord(a + 2) << 16; };
	if (word(file) != 0x00534641 || id >= (int)word(file + 4) || word(file + 8 + id * 8 + 4) != TILE_BYTES)
		return nullptr;
	const u32 from = file + word(file + 8 + id * 8);
	std::vector<u8> d(TILE_BYTES);
	for (u32 i = 0; i < TILE_BYTES; i += 2)
	{
		const u16 w = artCart->romWord(from + i);
		memcpy(&d[i], &w, 2);
	}
	return &pictures.emplace(id, std::move(d)).first->second;
}
static void loaded()	// a save was loaded: video memory holds what it held then
{
	newPictures(-1);
	patchedAt = 0;
	beyond.stage = -1;
}
static const Beyond *beyondOf(int layer, int row, int side, int *index, size_t *next)	// next: 0 at first; a row can have two ends
{
	startBeyond();
	if (beyond.stage != rd16(STAGE) || beyond.stage < 0 || beyond.stage >= STAGES || !artStarted)
		return nullptr;
	StageArt& art = stageArt[beyond.stage];
	if (art.state != 2)
	{
		makeArt(beyond.stage);
		while (art.state != 2)
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	for (size_t i = *next; i < art.parts.size(); i++)
	{
		const Beyond& b = art.parts[i];
		if (b.layer == layer && b.side == side && row >= b.row0 && row < b.row0 + b.rows)
		{
			*index = (int)i * 16 + row - b.row0;
			*next = i + 1;
			return &b;
		}
	}
	return nullptr;
}
constexpr int ANIM_KEY = 1 << 20;	// pictures of animated scenery: these stay in game memory
static int spareFor(int id)
{
	const u8 *src;
	if (id >= BEYOND_KEY)
		src = stageArt[beyond.stage].parts[(id - BEYOND_KEY) / 16].pics[(id - BEYOND_KEY) % 16].data();
	else if (id >= ANIM_KEY)
		src = &mem_b[(0x8C40D300 + (id - ANIM_KEY) * TILE_BYTES) & RAM_MASK];
	else
	{
		const std::vector<u8> *pic = pictureOf(id);
		if (pic == nullptr)
			return -1;
		src = pic->data();
	}
	int best = 0;
	static const bool check = getenv("MS6_SPARES") != nullptr;	// checks only: is there room, and does nobody else write there
	static u64 sum[SPARE_MAX];
	for (int i = 0; i < SPARE_MAX; i++)
	{
		if (spare[i].id == id && check && sum[i] != XXH64(&vram[(SPARE_VRAM + i * TILE_BYTES) & VRAM_MASK], TILE_BYTES, 0))
			printf("SPARE %d overwritten at %u\n", i, clockNow);
		if (spare[i].id == id)
		{
			spare[i].used = clockNow;
			return i;
		}
		if (spare[i].used < spare[best].used)
			best = i;
	}
	if (clockNow - spare[best].used < 3)	// may still be on the screen
	{
		if (check)
			printf("SPARE none left at %u for %x\n", clockNow, id);
		return -1;
	}
	if (check && spare[best].used == 0)
	{
		int n = 0;
		for (u32 i = 0; i < TILE_BYTES; i++)
			n += vram[(SPARE_VRAM + best * TILE_BYTES + i) & VRAM_MASK] != 0;
		printf("SPARE %d first used at %u: %d bytes there before\n", best, clockNow, n);
	}
	spare[best] = { id, clockNow };
	WriteMemBlock_nommu_ptr(0xA4000000 | (SPARE_VRAM + best * TILE_BYTES), (const u32 *)src, TILE_BYTES);
	if (check)
		sum[best] = XXH64(&vram[(SPARE_VRAM + best * TILE_BYTES) & VRAM_MASK], TILE_BYTES, 0);
	return best;
}
static void unpatch()
{
	if (patchedAt)
		WriteMem32(patchedAt, patchedWas);
	patchedAt = 0;
}

static bool touchesMargin(const Vtx *q)
{
	float x0 = q[0].x, x1 = x0, y0 = q[0].y, y1 = y0;
	for (int i = 1; i < 4; i++)
	{
		x0 = std::min(x0, q[i].x); x1 = std::max(x1, q[i].x);
		y0 = std::min(y0, q[i].y); y1 = std::max(y1, q[i].y);
	}
	if (ms6half.on)	// what has just left the picture is still in the halfway one
		return y1 > -48.f && y0 < 528.f && x1 > MARGIN_L - 48.f && x0 < MARGIN_R + 48.f && (x0 < 0.f || x1 > 640.f || y0 < 0.f || y1 > 480.f);
	return y1 > 0.f && y0 < 480.f && x1 > MARGIN_L && x0 < MARGIN_R && (x0 < 0.f || x1 > 640.f);
}

// Continue tile q beyond its left (side 0) or right (side 1) edge, mirrored, never over the 4:3 picture
static bool mirrored(const Vtx *q, int side, Vtx *m)
{
	for (int k = 0; k < 2; k++)		// k: top, bottom
	{
		const Vtx& l = q[k];
		const Vtx& r = q[2 + k];
		m[k] = l; m[2 + k] = r;
		if (side == 0)
		{
			m[k].x = 2 * l.x - r.x; m[k].y = 2 * l.y - r.y; m[k].u = r.u; m[k].v = r.v;
			m[2 + k] = l;
		}
		else
		{
			m[k] = r;
			m[2 + k].x = 2 * r.x - l.x; m[2 + k].y = 2 * r.y - l.y; m[2 + k].u = l.u; m[2 + k].v = l.v;
		}
	}
	for (int k = 0; k < 2; k++)
	{
		Vtx& l = m[k];
		Vtx& r = m[2 + k];
		const float w = r.x - l.x;
		if (w <= 0.f)
			return false;
		if (side == 0 && r.x > 0.f)
		{
			if (l.x >= 0.f) return false;
			const float t = -l.x / w;
			r.x = 0.f; r.y = l.y + (r.y - l.y) * t; r.u = l.u + (r.u - l.u) * t;
		}
		else if (side == 1 && l.x < 640.f)
		{
			if (r.x <= 640.f) return false;
			const float t = (640.f - l.x) / w;
			l.x = 640.f; l.y = l.y + (r.y - l.y) * t; l.u = l.u + (r.u - l.u) * t;
		}
	}
	return touchesMargin(m);
}
static void mirror(u32 slot, const Vtx *q, int side)
{
	Vtx m[4];
	if (mirrored(q, side, m))
		append(slot, m);
}

// Continue the picture beyond the line x=axis with tile q mirrored there (just in front of any filler)
static void foldAt(u32 slot, const Vtx *q, float axis, int side, float depth = 1.0001f)
{
	Vtx m[4];
	for (int k = 0; k < 2; k++)
	{
		const Vtx& l = q[k];
		const Vtx& r = q[2 + k];
		m[k] = r; m[2 + k] = l;
		m[k].x = 2 * axis - r.x; m[2 + k].x = 2 * axis - l.x;
		Vtx& c = side == 0 ? m[2 + k] : m[k];	// the corner at the line
		if (side == 0 ? c.x > axis : c.x < axis)
		{
			c.u += (axis - c.x) * (m[2 + k].u - m[k].u) / (m[2 + k].x - m[k].x);
			c.x = axis;
		}
		m[k].z = m[2 + k].z = l.z * depth;
	}
	if (side == 0 ? axis > 0.5f : axis < 639.5f)
		return;		// never over the 4:3 picture
	if (touchesMargin(m))
		append(slot, m);
}
// More wall: repeat columns a..b of tile q (every second time mirrored) from the edge outwards
static void repeatStrip(u32 slot, const Vtx *q, float a, float b, int side)
{
	const float px = (q[2].x - q[0].x) / 256.f, w = b - a;
	for (int n = 0; n < 4; n++)
	{
		const float l = side == 0 ? a - (n + 1) * w : b + n * w;	// tile columns
		const bool flip = (n & 1) == 0;
		Vtx m[4];
		for (int k = 0; k < 4; k++)
		{
			const bool right = k >= 2;
			const float pu = (q[2 + (k & 1)].u - q[k & 1].u) / 256.f;
			m[k] = q[k & 1];
			m[k].x = q[0].x + (l + (right ? w : 0.f)) * px;
			m[k].u = q[k & 1].u + (right != flip ? b : a) * pu;
			m[k].z *= 1.0001f;
		}
		if (side == 0 ? m[2].x > 0.5f : m[0].x < 639.5f)
			return;		// never over the 4:3 picture
		if (touchesMargin(m))
			append(slot, m);
	}
}
// The player's shots end at the edges of the wide picture instead of at 0 and 320 (the game's own 320-wide x), so what stands in the
// margins can be hit. Each player weapon's code reads the limits through its own literal; only those literals are turned to two words
// of our own. Enemies, enemy shots, camera and floors keep using the game's limits at 8CE93468/8CE9346C.
constexpr u32 SHOT_LIMITS = 0x8C001000;	// unused, always zero in the game
static const struct { u32 at; short x, w; } shotBoxes[] = {{0x8C23B7AC, -16, 32}, {0x8C23BA24, -8, 16}, {0x8C23D102, 16, 48}, {0x8C30D164, -48, 96},
		{0x8C23ECD6, 32, 48}, {0x8C23B52C, -32, 64}, {0x8C23B534, -48, 96}, {0x8C23B558, -48, 80}, {0x8C23B568, -32, 64}, {0x8C23B7B4, -32, 64},
		{0x8C23B840, -48, 72}, {0x8C23BA9E, -32, 64}, {0x8C30D16C, -16, 32}, {0x8C30D69C, -24, 48}};
static void widenShots()
{
	static const u32 left[] = { 0x8C088BF4, 0x8C08D210, 0x8C08D3CC, 0x8C08D698, 0x8C08D9D4, 0x8C08DC64, 0x8C08E0B0, 0x8C08EE5C, 0x8C08F4C8,
			0x8C0939E0, 0x8C093BC0, 0x8C095630, 0x8C09A54C, 0x8C09A900, 0x8C09D5CC };
	static const u32 right[] = { 0x8C088BF8, 0x8C08D214, 0x8C08D3D0, 0x8C08D69C, 0x8C08D9D8, 0x8C08DC68, 0x8C08E0B4, 0x8C08EE60, 0x8C08F4CC,
			0x8C0939E4, 0x8C093BC4, 0x8C095634, 0x8C09A550, 0x8C09A960 };
	WriteMem32(SHOT_LIMITS, rd32(0x8CE93468) - side());
	WriteMem32(SHOT_LIMITS + 4, rd32(0x8CE9346C) + side());
	for (u32 a : left)
		if (rd32(a) == 0x8CE93468)
			WriteMem32(a, SHOT_LIMITS);
	for (u32 a : right)
		if (rd32(a) == 0x8CE9346C)
			WriteMem32(a, SHOT_LIMITS + 4);
	// Slug shells, missiles, mines, grenades and some more go through the game's general "has left the screen" tests (8C068C20, 8C0690FC), which
	// enemies use too. There the shot's own box (x, y, width, height: words) is made side() larger at both sides instead: each box is read by the
	// player's shots alone. Mirrored shots turn the box round by -x - width, which keeps that. (A save made in the other wide shape has that one's boxes.)
	for (const auto& b : shotBoxes)
		for (int was : { 0, 54, 32 })
			if (was != side() && (short)rd16(b.at) == b.x - was && (short)rd16(b.at + 4) == b.w + 2 * was)
			{
				WriteMem16(b.at, (u16)(b.x - side()));
				WriteMem16(b.at + 4, (u16)(b.w + 2 * side()));
				break;
			}
}
// Everything leaves at the wide edges: enemies and what they fire, items, prisoners, what can be shot. Two general tests (object, box) say
// that something is outside and on its way out, and nearly all who ask delete it then; for them the box is made side() larger at both sides.
// What comes in is not touched by that. EDGE_KEPT: calls (as return addresses) that do something else with the answer, as whether something may appear
// or when a flyer comes back. The first time something asks it has the original's edge, so nothing made outside lives longer than it did.
constexpr u32 LEAVE_BOX = SHOT_LIMITS + 16;
static const u32 EDGE_KEPT[] = { 0x8C10CE64, 0x8C10CEAA, 0x8C10CFFE, 0x8C11C1C6, 0x8C1219AC, 0x8C120794 };
static void leftScreen(Sh4Context *ctx)
{
	static std::unordered_map<u32, u32> asked;	// object: when it asked last
	static u32 last, since;
	const u32 o = ctx->r[4], box = ctx->r[5];
	if (clockNow - last > 2)	// (a state was loaded or a stage begins: they may have asked before)
	{
		asked.clear();
		since = clockNow;
	}
	last = clockNow;
	const auto was = asked.find(o);
	const bool first = clockNow - since > 2 && (was == asked.end() || clockNow - was->second > 2);
	asked[o] = clockNow;
	const auto same = [](u32 a) { return [a](const auto& b) { return b.at == a; }; };
	const bool wide = !first && std::find(std::begin(EDGE_KEPT), std::end(EDGE_KEPT), ctx->pr) == std::end(EDGE_KEPT)
			&& std::none_of(std::begin(shotBoxes), std::end(shotBoxes), same(box));
	static const char *const log = getenv("MS6_EDGELOG"), *const off = getenv("MS6_EDGE");	// tests; MS6_EDGE=0: as in the original
	if (log)
		printf("ASK %u obj %X from %X step %X x %d y %d first %d wide %d\n", clockNow, o, ctx->pr, rd32(o + 8), (s16)(rd32(rd32(o + 0x88) + 20) >> 16) - (s16)rd16(0x8C3F56B2),
			(s16)(rd32(rd32(o + 0x88) + 24) >> 16) - (s16)rd16(0x8C3F56B6), first, wide);
	if (!wide || (off && *off == '0'))
		return;
	WriteMem16(LEAVE_BOX, (u16)(rd16(box) - side()));
	WriteMem16(LEAVE_BOX + 2, rd16(box + 2));
	WriteMem16(LEAVE_BOX + 4, (u16)(rd16(box + 4) + 2 * side()));
	WriteMem16(LEAVE_BOX + 6, rd16(box + 6));
	ctx->r[5] = LEAVE_BOX;
}
// --- Play width ---------------------------------------------------------------------------
// "Full": players (on foot and in Slugs) walk to the wide edges. 8C073970 makes their walking box from an
// 8 byte table entry and the limit words; its literals for left and right point at our wide limits instead.
// "Original": same picture, original walking and shots. The camera is told the position the player
// would have had at the original edge, so it moves exactly as in the original.
static bool fullArea = true;
struct Walker { u32 obj; int left, right; bool held; u32 seen; int x, feet; u32 feetSeen; int ground; };
constexpr u32 WALK_LIMITS = SHOT_LIMITS + 8;	// set for each walker just before his box is made
static Walker walkers[8];
static int floorEnd(const Walker& w, int side);
static int floorBelow(int x, int y, bool *open = nullptr);
static u32 walkTurn;
static Walker *walkerOf(u32 obj)
{
	for (Walker& w : walkers)
		if (w.obj == obj && w.obj != 0 && walkTurn - w.seen < 8)
			return &w;
	return nullptr;
}
static s16 rds16(u32 a) { return (s16)(rd32(a & ~3u) >> ((a & 2) * 8)); }
static void widenWalk()
{
	walkTurn++;
	if (rd32(0x8C073A04) == 0x8CE93468)
		WriteMem32(0x8C073A04, WALK_LIMITS);
	if (rd32(0x8C073A10) == 0x8CE9346C)
		WriteMem32(0x8C073A10, WALK_LIMITS + 4);
}
// 8C073970(object, box): remember the original box of everyone who has one
static void walkBox(Sh4Context *ctx)
{
	const u32 obj = ctx->r[4], box = ctx->r[5];
	Walker *w = walkerOf(obj);
	if (w == nullptr)
	{
		w = &walkers[0];
		for (Walker& o : walkers)
			if (walkTurn - o.seen > walkTurn - w->seen)
				w = &o;
		*w = {};
	}
	const int l = rds16(box) + (int)rd32(0x8CE93468);
	*w = { obj, l, l + rds16(box + 4) + (int)rd32(0x8CE9346C) - (int)rd32(0x8CE93468) - 320, ReadMem8(0x8C3FBA24) == 0, walkTurn,
		w->x, w->feet, w->feetSeen, w->ground };
	w->ground = std::abs(floorBelow(rds16(0x8C3F56B2) + w->x, w->feet + 8) - w->feet) <= 8 ? w->ground + 1 : 0;
	WriteMem32(WALK_LIMITS, rd32(0x8CE93468) - side() + floorEnd(*w, 0));
	WriteMem32(WALK_LIMITS + 4, rd32(0x8CE9346C) + side() - floorEnd(*w, 1));
}
// 8C0664E0(x, y, flags): a player's place for the camera. Callers keep the object at 12(r15) or 16(r15)
static void cameraInput(Sh4Context *ctx)
{
	const u32 obj = rd32(ctx->r[15] + (ctx->pr == 0x8C0738CC ? 16 : 12));
	Walker *w = walkerOf(obj);
	if (w == nullptr)
		return;
	const int cam = rds16(0x8C3F56B2), x = (s16)ctx->r[4] - cam;
	w->x = x;
	w->feet = (s16)ctx->r[5];
	w->feetSeen = walkTurn;
	if (!w->held)
		return;
	const int c = std::min(std::max(x, w->left), w->right);
	if (c != x)
		ctx->r[4] = (u32)(cam + c);
}
// 8C05E4D2(map, x, y): floor cell. Where a level's floor begins or ends just beside the original picture (the map's own end, or the
// first or last column that holds any floor), a player in the side area stands on that column carried on. Pits inside the level stay.
struct FloorSpan { u32 pic; int first, last; };
static FloorSpan floorSpan(u32 pic)
{
	static FloorSpan known[4];
	static int next;
	for (const FloorSpan& k : known)
		if (k.pic == pic)
			return k;
	const int w = (u16)rds16(pic + 4) * 2, h = (u16)rds16(pic + 6) * 2;
	const u32 base = rd32(0x8C30A834 + (u16)rds16(pic + 2) * 4);
	FloorSpan s { pic, w, -1 };
	if (rds16(pic + 2) != 0 && base >> 24 == 0x8C)
		for (int x = 0; x < w; x++)
		{
			const u32 col = base + 2 * (x + (u16)rds16(base + 2 * x));
			bool any = false;
			for (int y = 0; y < h && !any; y++)
				any = (rds16(col + 2 * y) & 0xff) != 0;
			if (any)
			{
				s.first = std::min(s.first, x);
				s.last = x;
			}
		}
	if (s.last < 0)
		s = { pic, 0, w - 1 };
	return known[next++ & 3] = s;
}
static void floorCell(Sh4Context *ctx)
{
	const Walker *who = walkerOf(rd32(0x8C3FB9BC));
	if (who == nullptr)
		return;
	const u32 map = ctx->r[4], pic = rd32(map + 48);
	if (pic >> 24 != 0x8C)
		return;
	const int x0 = (s16)(rds16(map + 52) * 16), x = (s16)ctx->r[5], screen = x - rds16(0x8C3F56B2);
	if (screen >= who->left && screen < who->right)
		return;
	const FloorSpan s = floorSpan(pic);
	const int first = x0 + s.first * 8, last = x0 + s.last * 8 + 7;
	if (screen < who->left && x < first && x >= first - 72)
		ctx->r[5] = (u32)first;
	else if (screen >= who->right && x > last && x <= last + 72)
		ctx->r[5] = (u32)last;
}

// Floors that are objects (8x8 cells of their own, 8C3FBA5C list) and end exactly where the original picture ends: carried on for players
// there too. One row per place: stage, side, and the floor's end in the level.
static const struct { int stage, side, at; } FLOOR_ENDS[] = {
	{ 7, 0, 0 },	// Mission 2, boss: the first platform
	{ 23, 1, 816 },	// Mission 5, last boss: the branches
};
static int floorObjectX(int x)
{
	const int cam = rds16(0x8C3F56B2);
	for (const auto& f : FLOOR_ENDS)
		if (f.stage == rd16(STAGE))
		{
			if (f.side && f.at - cam >= 308 && x >= f.at && x < f.at + 72)
				return f.at - 1;
			if (!f.side && f.at - cam <= 12 && x < f.at && x >= f.at - 72)
				return f.at;
		}
	return x;
}
// 8C076D60(map, x, y, dx, dy): which floors are near (x in 16.16, from the map the object stands on)
static void floorsNear(Sh4Context *ctx)
{
	if (walkerOf(rd32(0x8C3FB9BC)) == nullptr)
		return;
	const int x = ((int)ctx->r[5] + (ctx->r[4] ? (int)rd32(ctx->r[4] + 28) : 0)) >> 16;
	ctx->r[5] += (u32)(floorObjectX(x) - x) << 16;
}
// 8C07713C(map, x, y): its floor cell
static void floorObjectCell(Sh4Context *ctx)
{
	if (walkerOf(rd32(0x8C3FB9BC)) == nullptr)
		return;
	const int x = (s16)ctx->r[5] + ((int)rd32(ctx->r[4] + 20) >> 16);
	ctx->r[5] += (u32)(floorObjectX(x) - x);
}

// The highest floor at level column x from y down (y counts upwards here): the level's own maps with their ends carried on, and floor objects.
constexpr int NO_FLOOR = -30000;
static int floorBelow(int x, int y, bool *open)	// open: the floor is not plain solid ground, one may be able to drop through it
{
	int best = NO_FLOOR;
	if (open)
		*open = false;
	for (int layer = 0; layer < 3; layer++)
	{
		const u32 map = 0x8C3F56B8 + 8324 * layer, pic = rd32(map + 48);
		if (pic >> 24 != 0x8C || rds16(pic + 2) == 0)
			continue;
		const FloorSpan s = floorSpan(pic);
		const int top = (s16)(rds16(map + 54) * 16), h = (u16)rds16(pic + 6) * 2;
		const u32 base = rd32(0x8C30A834 + (u16)rds16(pic + 2) * 4);
		int c = (x - (s16)(rds16(map + 52) * 16)) >> 3;
		if (s.last < s.first || c < s.first - 9 || c > s.last + 9 || base >> 24 != 0x8C)
			continue;
		c = std::min(std::max(c, s.first), s.last);
		const u32 col = base + 2 * (c + (u16)rds16(base + 2 * c));
		for (int r = std::max((top - 1 - y) >> 3, 0); r < h; r++)
			if (rds16(col + 2 * r) & 0xff)
			{
				if (top - r * 8 > best)
				{
					best = top - r * 8;
					if (open)
						*open = (rds16(col + 2 * r) & 0xff00) != 0;
				}
				break;
			}
	}
	const u32 used = rd32(0x8C3FC11C) | rd32(0x8C3FC120) | rd32(0x8C3FC124);
	const int at = floorObjectX(x);
	for (int i = 0; i < 32; i++)
	{
		const u32 o = 0x8C3FBA5C + 48 * i, pic = rd32(o + 40);
		if (!(used >> i & 1) || pic >> 24 != 0x8C)
			continue;
		const int px = ((int)rd32(o + 20) >> 16) + rds16(pic) * 8, top = ((int)rd32(o + 24) >> 16) - rds16(pic + 2) * 8 + 8;
		if (at + 7 >= px && at < px + rds16(pic + 4) * 8 && top - rds16(pic + 6) * 8 < y)
			best = std::max(best, std::min(top, y));
	}
	return best < rds16(0x8C3F56B6) ? NO_FLOOR : best;	// (below the picture is no floor either: he would be lost there)
}
// A pit in the side area whose other side is not in the picture would be a trap: the floor's edge is the player's limit there, as long as the
// original limit stands on floor. Returns by how much the limit is closer than the wide one. The box only stops walking outwards, it does not push.
static int pitEnd(int start, int y, int from, int right)
{
	const int cam = rds16(0x8C3F56B2), d = right ? 1 : -1, wide = from + d * side(), seen = right ? 320 + side() : -side();
	int edge = 0, far = 0;
	bool pit = false;
	for (int x = (cam + start) & ~7; right ? x < cam + seen : x + 7 >= cam + seen; x += 8 * d)
	{
		const int f = floorBelow(x, y + 24);
		if (f != NO_FLOOR)
		{
			y = f;
			if (pit && ++far >= 2)
				pit = false;
		}
		else if (!pit)
		{
			pit = true;
			far = 0;
			edge = (right ? x : x + 7) - cam - d * 8;
		}
		else
			far = 0;
	}
	if (!pit)
		return 0;
	if ((edge - from) * d < 0)
		edge = from;
	return std::max((wide - edge) * d, 0);
}
static int floorEnd(const Walker& w, int side)
{
	if (walkTurn - w.feetSeen > 90)
		return 0;
	const int cam = rds16(0x8C3F56B2), d = side ? 1 : -1, from = side ? w.right : w.left, wide = from + d * ms6wide::side();
	const bool stands = w.ground > 12;	// (in the air only floors below him count: he may not reach one above)
	const int start = side ? std::max(from, std::min(w.x, wide)) : std::min(from, std::max(w.x, wide));
	int y = floorBelow((cam + start) & ~7, w.feet + (stands ? 24 : -8));
	if (y == NO_FLOOR)
		y = floorBelow((cam + start) & ~7, w.feet + 8);	// (just landed)
	if (y == NO_FLOOR)
		return 0;
	int end = pitEnd(start, y, from, side);
	// from a floor he can drop through he may land on the ones below: a pit there counts as well
	bool open;
	for (int n = 0; n < 4 && floorBelow((cam + from) & ~7, y + 24, &open) != NO_FLOOR && open; n++)
	{
		y = floorBelow((cam + from) & ~7, y - 24);
		if (y == NO_FLOOR)
			break;
		end = std::max(end, pitEnd(from, y, from, side));
	}
	return end;
}

static void finishLayer()
{
	if (ends.layer < 0)
		return;
	for (int side = 0; side < 2; side++)
		for (int row = 0; row < 8; row++)
		{
			const RowEnd& e = ends.row[side][row];
			if (!e.any || (side == 0 ? e.q[0].x <= MARGIN_L : e.q[2].x >= MARGIN_R))
				continue;
			if (e.col < 0 || e.col >= ends.width)	// a layer that moves by itself and names no columns: stage 16's sky at the flight's beginning and end (of the sea there only the first line is seen)
			{
				Vtx m[4];
				if ((row == 2 || row == 3) && rd16(STAGE) == 16 && mirrored(e.q, side, m))
					append(e.slot, m);
				continue;
			}
			int col = e.col + (side == 0 ? -1 : 1);
			const bool round = col < 0 || col >= ends.width;
			if (round && !ends.loops)
				continue;	// the map ends here: mirrored already
			col = (col + ends.width) % ends.width;	// (a repeating layer: its last picture joins its first)
			const int id = (int)rd32(ends.map + (row + col * ends.height) * 4);
			if (id < 0 && !round)
				continue;
			const int s = id < 0 ? -1 : spareFor(id);
			if (s < 0)
			{
				mirror(e.slot, e.q, side);
				continue;
			}
			Vtx q[4];
			for (int k = 0; k < 4; k++)
			{
				q[k] = e.q[k];
				q[k].x += side == 0 ? e.q[0].x - e.q[2].x : e.q[2].x - e.q[0].x;
			}
			const int n = (int)rd32(LIST_COUNT);
			if (touchesMargin(q))
				append(e.slot, q);
			if ((int)rd32(LIST_COUNT) > n)
				borrowed[n] = s + 1;
		}
	ends.layer = -1;
}

static u32 beyondDrawn[4][16][2];
// The level map's picture number for a cell of the layer being drawn
static int id0(u32 sp, int row, int col)
{
	return (int)rd32(rd32(sp + 124) + (row + col * (int)rd32(sp + 116)) * 4);
}
// The scene after Mission 2's boss (trucks on the bridge): three pictures side by side (256 x 256, two rows, list 8C31F2D0), the first 64 columns filler.
// foldAt() continues it by turning it over; over that go pieces of its own art that show no mirror line. Places and sources in columns and lines of the
// picture the piece is taken from (cell: 0, 2, 4 upper, 1, 3, 5 lower), so a place can lie far outside of it.
static void bridgeOn(u32 slot, const Vtx *q, u32 cell)
{
	if (cell == 0 ? q[0].x + (q[2].x - q[0].x) / 4 > 0.5f : cell == 2 || cell == 3 ? q[0].x > 192.f || q[0].x < 128.f : cell >= 4 && q[2].x < 639.5f)
		return;		// never over the 4:3 picture
	struct Corner { float y, v; int a; };
	auto put = [&](float x0, float x1, float u0, float u1, Corner lt, Corner lb, Corner rt, Corner rb, float depth) {	// left top, left bottom, right top, right bottom
		Vtx m[4];
		const float X[4] = { x0, x0, x1, x1 }, U[4] = { u0, u0, u1, u1 };
		const Corner C[4] = { lt, lb, rt, rb };
		const bool up = q[0].y > q[1].y;	// (corners in the order of the game's own quad)
		const Vtx &t = q[up ? 1 : 0], &l = q[up ? 0 : 1], &r = q[up ? 3 : 2];
		for (int k = 0; k < 4; k++)
		{
			const int c = up ? k ^ 1 : k;
			m[k] = q[k];
			m[k].x = t.x + (r.x - t.x) * X[c] / 256.f; m[k].y = t.y + (l.y - t.y) * C[c].y / 256.f; m[k].z = t.z * depth;
			m[k].u = t.u + (r.u - t.u) * U[c] / 256.f; m[k].v = t.v + (l.v - t.v) * C[c].v / 256.f;
			m[k].col = (m[k].col & 0xFFFFFF) | (u32)C[c].a << 24;
		}
		if (touchesMargin(m))
			append(slot, m);
	};
	auto top = [](float x) { return 221.f + 0.41f * (x - 255.f); };	// the cable's upper edge in the last picture; it is 53 lines high
	if (cell == 0)
	{	// left: the sky turned over, wider and rising; its lowest part ends above the roofs
		put(-10.f, 64.f, 104.f, 64.f, { 0, 12, 255 }, { 170, 182, 255 }, { 0, 0, 255 }, { 170, 170, 255 }, 1.0002f);
		put(-10.f, 64.f, 104.f, 64.f, { 170, 182, 255 }, { 256, 238, 255 }, { 170, 170, 255 }, { 256, 255.5f, 255 }, 1.0002f);
	}
	else if (cell == 2)	// the roofs further on in the city
	{
		put(-266.f, -228.f, 151.f, 113.5f, { 241, 241, 0 }, { 250, 250, 255 }, { 241, 241, 0 }, { 250, 250, 255 }, 1.0003f);
		put(-266.f, -228.f, 151.f, 113.5f, { 250, 250, 255 }, { 256, 255.5f, 255 }, { 250, 250, 255 }, { 256, 255.5f, 255 }, 1.0003f);
		put(-228.f, -192.f, 113.5f, 78.f, { 241, 241, 0 }, { 250, 250, 255 }, { 241, 241, 0 }, { 250, 250, 0 }, 1.0003f);
		put(-228.f, -192.f, 113.5f, 78.f, { 250, 250, 255 }, { 256, 255.5f, 255 }, { 250, 250, 0 }, { 256, 255.5f, 0 }, 1.0003f);
	}
	else if (cell == 3)
	{
		put(-266.f, -192.f, 151.f, 78.f, { 0, .5f, 255 }, { 80, 80, 255 }, { 0, .5f, 255 }, { 80, 80, 255 }, 1.0003f);
		put(512.f, 590.f, 90.f, 168.f, { 0, .5f, 255 }, { 80, 80, 255 }, { 0, .5f, 255 }, { 80, 80, 255 }, 1.0002f);
		// the road, from here to there
		put(-266.f, -217.f, 73.f, 122.f, { 80, 80, 255 }, { 256, 255.5f, 255 }, { 80, 80, 255 }, { 256, 255.5f, 255 }, 1.0002f);
		put(-217.f, -192.f, 122.f, 147.f, { 80, 80, 255 }, { 256, 255.5f, 255 }, { 80, 80, 0 }, { 256, 255.5f, 0 }, 1.0002f);
		put(-217.f, -192.f, 122.f, 147.f, { 145, 145, 255 }, { 158, 158, 255 }, { 145, 145, 255 }, { 158, 158, 255 }, 1.0003f);	// (the kerb has a joint just there)
		put(512.f, 537.f, 172.f, 197.f, { 80, 80, 0 }, { 256, 255.5f, 0 }, { 80, 80, 255 }, { 256, 255.5f, 255 }, 1.0002f);
		put(537.f, 590.f, 197.f, 250.f, { 80, 80, 255 }, { 256, 255.5f, 255 }, { 80, 80, 255 }, { 256, 255.5f, 255 }, 1.0002f);
	}
	else if (cell == 4)
	{
		// right: the sky turned over, wider; its lowest part ends at the thick cable, which goes on downwards here
		put(256.f, 346.f, 255.5f, 197.5f, { 0, 0, 255 }, { 175, 175, 255 }, { 0, 0, 255 }, { 175, 175, 255 }, 1.0002f);
		for (float x = 256.f; x < 346.f; x += 18.f)
		{
			const float u0 = 255.5f - (x - 256.f) * 0.65f, u1 = u0 - 11.7f;
			put(x, x + 18.f, u0, u1, { 175, 175, 255 }, { top(x) + 1.f, top(u0) - 1.5f, 255 }, { 175, 175, 255 }, { top(x + 18.f) + 1.f, top(u1) - 1.5f, 255 }, 1.0002f);
		}
		// the cable's own art, backwards along its slope: the shade goes on without a step. (its lowest part comes from the picture below)
		put(256.f, 299.f, 256.f, 213.f, { top(256.f), top(256.f), 255 }, { 256, 255.9f, 255 }, { top(299.f), top(213.f), 255 }, { 291.3f, 255.9f, 255 }, 1.0004f);
		put(299.f, 346.f, 213.f, 166.f, { top(299.f), top(213.f), 255 }, { top(299.f) + 53.f, top(213.f) + 53.f, 255 }, { top(346.f), top(166.f), 255 }, { top(346.f) + 53.f, top(166.f) + 53.f, 255 }, 1.0004f);
	}
	else if (cell == 5)
		put(256.f, 299.f, 256.f, 213.f, { 0, 0.1f, 255 }, { top(256.f) - 203.f, top(256.f) - 203.f, 255 }, { 35.3f, 0.1f, 255 }, { top(299.f) - 203.f, top(213.f) - 203.f, 255 }, 1.0004f);
}
// Stage 9's street stops along a slope the 4:3 camera climbs beside (y = 1448 - x / 4 from column 2720 to 3360, black above it): on the left the
// walls go on past it, turned over there (from the tile of row 2 and, where that ends, of row 3)
static void slopeOn(u32 slot, const Vtx *q, int col, int row)
{
	const float px = (q[2].x - q[0].x) / 256.f, py = (q[1].y - q[0].y) / 256.f, left = col * 256.f, top = row * 256.f;
	if (px <= 0.f || py <= 0.f)
		return;
	const float from = std::max(left, 2720.f), kink = 2804.f, to = std::min({ left + 256.f, 3360.f, left - q[0].x / px });	// never over the 4:3 picture
	for (int part = 0; part < (row == 2 ? 2 : 1); part++)
	{
		const float x[2] = { part ? std::max(from, kink) : from, part ? to : std::min(to, kink) };
		if (x[1] <= x[0])
			continue;
		Vtx m[4];
		for (int k = 0; k < 4; k++)
		{
			const float line = 1449.f - x[k / 2] / 4.f;
			const float s = k & 1 ? (row == 2 ? line : 768.f) : row == 2 ? std::min(line + 20.f, 768.f) : std::max(line + 20.f, 768.f);	// its line in the street
			const Vtx &a = q[k & 2], &b = q[(k & 2) + 1];
			m[k] = q[k];
			m[k].x = q[0].x + (x[k / 2] - left) * px;
			m[k].y = q[0].y + (2.f * line - s - top) * py;
			m[k].z = q[0].z * 1.0001f;
			m[k].u = q[0].u + (q[2].u - q[0].u) * (x[k / 2] - left) / 256.f;
			m[k].v = a.v + (b.v - a.v) * (s - top) / 256.f;
		}
		if (touchesMargin(m))
			append(slot, m);
	}
}
// The game's visibility test for one tile is over (quad: offset of its corners in the stack frame)
static void tileTested(Sh4Context *ctx, u32 quad, bool ring5)
{
	const u32 sp = ctx->r[15];
	Vtx q[4];
	memcpy(q, &mem_b[(sp + quad) & RAM_MASK], sizeof(q));
	const u32 slot = rd32(sp + 128);
	const bool shown = (s32)rd32(sp + 84) < 0;
	if (ring5 && ends.layer != (int)rd32(sp + 140))
		finishLayer();
	if (!shown && touchesMargin(q))
		append(slot, q);
	if (!ring5)
	{
		const u32 cell = (rd32(sp + 124) - 0x8C31F2D0) / 8;	// (trucks on the bridge, bridgeOn())
		if (cell < 2)
			foldAt(slot, q, q[0].x + (q[2].x - q[0].x) / 4, 0);
		else if (cell == 4 || cell == 5)
			foldAt(slot, q, q[2].x, 1);
		if (cell < 6)
			bridgeOn(slot, q, cell);
		return;
	}
	const int layer = (int)rd32(sp + 140), col = (int)rd32(sp + 80), row = (int)rd32(sp + 76);
	const int width = (int)rd32(sp + 120);
	const bool loops = rd32(sp + 72) & 1;
	const int stage = rd16(STAGE);
	if (log() && stage >= 0)
	{
		const u32 map = rd32(sp + 124);
		auto cell = [&](int c) { return c < 0 || c >= width ? -99 : (int)rd32(map + (row + c * (int)rd32(sp + 116)) * 4); };
		printf("WTILE f=%u st=%d layer=%d col=%d/%d row=%d loop=%d x=%.0f..%.0f y=%.0f z=%g shown=%d state=%d id=%d left=%d right=%d n=%d\n", (unsigned)FrameCount, stage, layer, col, width, row,
				loops, q[0].x, q[2].x, q[0].y, q[0].z, shown, (int)rd32(rd32(sp + 148)), cell(col), cell(col - 1), cell(col + 1), (int)rd32(LIST_COUNT));
	}
	if (ends.layer != layer)
	{
		finishLayer();
		memset(&ends, 0, sizeof(ends));
		ends.layer = layer; ends.width = width; ends.loops = loops; ends.height = (int)rd32(sp + 116); ends.map = rd32(sp + 124);
	}
	if (row >= 0 && row < 8 && (s32)rd32(rd32(sp + 148)) == -1)
		for (int side = 0; side < 2; side++)
		{
			RowEnd& e = ends.row[side][row];
			if (!e.any || (side == 0 ? q[0].x < e.q[0].x : q[2].x > e.q[2].x))
			{
				e.any = true; e.col = col; e.slot = slot;
				memcpy(e.q, q, sizeof(q));
			}
		}
	if (loops)
		return;
	if (stage == 9 && layer == 0 && col >= 10 && col <= 13 && (row == 2 || (row == 3 && col == 10)) && q[0].x < 0.f)
		slopeOn(slot, q, col, row);
	bool made[2] = { false, false };	// this side's art beyond the end is drawn from our own pictures
	int side = 0, index;
	size_t next = 0;
	while (side < 2)
	{
		const Beyond *b = beyondOf(layer, row, side, &index, &next);
		if (b == nullptr)
		{
			side++;
			next = 0;
			continue;
		}
		const int last = side ? (b->end - 1) / 256 : b->end / 256, w256 = side ? last - col : col - last;
		if (w256 < 0 || w256 > 1)
			continue;
		made[side] = true;
		if (b->pics.empty())
			continue;	// (open sky)
		const float px = (q[2].x - q[0].x) / 256.f, at = q[0].x + (b->end - col * 256) * px;
		if (layer >= 0 && layer < 3 && !b->inner)
		{
			if (side) { edge[layer].r = true; edge[layer].rx = at; }
			else { edge[layer].l = true; edge[layer].lx = at; }
		}
		const float over = side ? 640.f - at : at;	// (it can begin a few columns inside the art, but never over the 4:3 picture)
		if (over > 10.5f * px || beyondDrawn[layer & 3][row & 15][side] == clockNow)
			continue;	// never over the 4:3 picture; once is enough
		Vtx m[4];
		for (int k = 0; k < 4; k++)
		{
			const int t = (side ? 0 : 128) + (k >= 2 ? 128 : 0);
			m[k] = q[k & 1];
			m[k].x = at + (k >= 2 ? 128 : 0) * px - (side ? 0 : 128) * px;
			m[k].u += (q[2 + (k & 1)].u - q[k & 1].u) * t / 256.f;
			m[k].z *= 1.0001f;
		}
		if (b->from > 0 && row == b->row0)
			for (int k = 0; k < 4; k += 2)
			{
				const int top = m[k].y < m[k + 1].y ? k : k + 1, low = top ^ 1;
				m[top].y += (m[low].y - m[top].y) * b->from / 256;
				m[top].v += (m[low].v - m[top].v) * b->from / 256;
			}
		if (b->lines < 256 && row == b->row0 + b->rows - 1)
			for (int k = 0; k < 4; k += 2)
			{
				const int top = m[k].y < m[k + 1].y ? k : k + 1, low = top ^ 1;
				m[low].y = m[top].y + (m[low].y - m[top].y) * b->lines / 256;
				m[low].v = m[top].v + (m[low].v - m[top].v) * b->lines / 256;
			}
		if (over > 0.f)
			for (int k = side ? 0 : 2; k < (side ? 2 : 4); k++)
			{
				const int o = k ^ 2;	// the corner opposite
				m[k].u += (m[o].u - m[k].u) * over / std::fabs(m[o].x - m[k].x);
				m[k].x = side ? 640.f : 0.f;
			}
		if (!touchesMargin(m))
			continue;
		if (stage == 0 && layer == 2 && side == 0 && b->pics.size() == 8)
			index += grassTurn;
		const int s = spareFor(BEYOND_KEY + index), n = (int)rd32(LIST_COUNT);
		if (s < 0)
		{
			made[side] = false;
			continue;
		}
		append(slot, m);
		if ((int)rd32(LIST_COUNT) > n)
		{
			borrowed[n] = s + 1;
			beyondMap[n] = true;
		}
		beyondDrawn[layer & 3][row & 15][side] = clockNow;
	}
	if (made[0] && made[1])
		return;
	if (stage == 18)
	{	// Mission 5's opening: pictures of 32..704 and, on the nearer layers, 32..1344; the rest is filler
		const float x0 = q[0].x - col * (q[2].x - q[0].x), px = (q[2].x - q[0].x) / 256.f;
		const bool ends2 = col == 2 && (s32)rd32(rd32(sp + 124) + (row + 3 * (int)rd32(sp + 116)) * 4) < 0;
		if (made[col >= 2])
			;
		else if (col == 0)
			foldAt(slot, q, x0 + 32 * px, 0);
		else if (col == 2 && layer == 1 && !ends2)	// two pictures meet: only where the second one is empty
			foldAt(slot, q, x0 + 704 * px, 1, 0.9999f);
		else if (ends2 || col >= 4)
			foldAt(slot, q, x0 + (ends2 ? 704 : 1344) * px, 1);
		return;
	}
	if (stage == 20)
	{	// the shaft's walls; the map's last 64 columns are filler
		if (col == 0 && !made[0])
			repeatStrip(slot, q, 0, 36, 0);
		else if (col == 2 && !made[1])
			repeatStrip(slot, q, 156, 192, 1);
		return;
	}
	// The level ends inside a tile: fold there, with the tile before it too when the last one shows little. Stages 1 and 9 climb,
	// and their rows end at different columns; stage 23's upper part also begins inside a tile
	const float w = q[2].x - q[0].x;
	for (int side = 1; side >= 0; side--)
	{
		if (made[side])
			continue;
		const int out = side ? 1 : -1;
		auto cell = [&](int c) { return c < 0 || c >= width ? -1 : id0(sp, row, c); };
		for (int c = col; c != col + 2 * out; c += out)
		{
			const int id = cell(c);
			const bool end = side ? c == width - 1 || ((stage == 1 || stage == 9) && cell(c + 1) < 0) : (stage == 23 || (stage == 1 && layer == 0)) && cell(c - 1) < 0;
			if (id < 0 || !end)
				continue;
			const int filler = fillerColumns(id, side);
			if (!filler)
				break;
			const float at = q[0].x + (c - col) * w + (side ? 256 - filler : filler) * w / 256;
			foldAt(slot, q, at, side);
			if (c == col && layer >= 0 && layer < 3)
			{
				if (side) { edge[layer].r = true; edge[layer].rx = at; }
				else { edge[layer].l = true; edge[layer].lx = at; }
			}
			if (side && c == width - 1 && c == col && col != 0)
				return;
			break;
		}
	}
	if (col == 0 && !made[0])
	{
		mirror(slot, q, 0);
		if (layer >= 0 && layer < 3) { edge[layer].l = true; edge[layer].lx = q[0].x; }
	}
	if (col == width - 1 && !made[1])
	{
		mirror(slot, q, 1);
		if (layer >= 0 && layer < 3) { edge[layer].r = true; edge[layer].rx = q[2].x; }
	}
}

// The game writes its display list to RAM first; this is its write pointer
static u32 taBytes()
{
	return rd32(0x8C3656AC);
}
static void beginFree()
{
	freeRun = true;
	taMark = taBytes();
}
static void endFree()
{
	if (freeRun)
	{
		const u32 n = taBytes() - taMark;
		if (n < 0x10000)
			freeTaBytes += n;
	}
	freeRun = false;
}
static void freeIf(bool f)
{
	endFree();
	if (f)
		beginFree();
}

// Sprite piece tested by the game (8C0D13A6): keep it if it is in the margin
static void pieceTested(Sh4Context *ctx)
{
	const u32 sp = ctx->r[15];
	const int count = rd16(0x8C3BB9DE);
	const int rec = (count + 1) & 2047;
	addedPiece[rec] = false;
	if ((s32)rd32(sp + 84) < 0 || count > 1700)
		return;
	Vtx q[4];
	memcpy(q, &mem_b[rd32(sp + 108) & RAM_MASK], sizeof(q));
	if (!touchesMargin(q))
		return;
	addedPiece[rec] = true;
	WriteMem32(sp + 84, (u32)-1);
	beginFree();
}
static bool pieceAt(u32 list, u32 i)
{
	return addedPiece[rd16(list + (i & 2047) * 2) & 2047];
}

constexpr u32 ANIM_REC = 0x8C408410, ANIM_SLOT = 0x8C4083AC, ANIM_QUAD = 0x8C6E81E4;
// Picture number of the piece beside the one in this slot, left (side 0) or right (pieces are 128 units apart and repeat), or -1
static int idBeside(int s, int side, bool atStart)
{
	const int id = (int)rd32(ANIM_SLOT + s * 20);
	int rec = -1, phase = -1;
	for (int i = 0; i < 9 && rec < 0; i++)
		if ((int)rd32(ANIM_REC + i * 64) == s)
			for (int k = 0; k < 8 && phase < 0; k++)
				if ((int)rd32(ANIM_REC + i * 64 + 20 + k * 4) == id)
				{
					rec = i;
					phase = k;
				}
	if (rec < 0)
		return -1;
	auto w = [](int i, int o) { return (int)rd32(ANIM_REC + i * 64 + o); };
	int best = -1, last = -1;
	for (int i = 0; i < 9; i++)
	{
		if (w(i, 0) == -2 || w(i, 4) != w(rec, 4) || w(i, 12) != w(rec, 12))
			continue;
		if (w(i, 8) == w(rec, 8) + (side ? 128 : -128))
			best = i;
		if (last < 0 || (side ? w(i, 8) < w(last, 8) : w(i, 8) > w(last, 8)))
			last = i;
	}
	// the first piece: the one before it is the last if the row repeats, and also at the very start of the map (and the other way round)
	if (best < 0 && (w(rec, 60) == 0 || (!side && (s32)rd32(ANIM_SLOT + s * 20 + 16) > 0) || atStart))
		best = last;
	return best < 0 ? -1 : w(best, 20 + phase * 4);
}
// A layer's map can end in one row and go on in the next (the trees above the grass of stage 0), and the moving pieces can go on where the map ends
// (the rocks of stage 17): is there a tile of the map or another moving piece beside this one?
static bool goesOn(int layer, const Vtx *q, int side, bool tiles = true)
{
	for (int n = tiles ? std::min((int)rd32(LIST_COUNT), LIST_MAX) - 1 : -1; n >= 0; n--)
		if ((int)rd32(LIST_SLOT + n * 4) / 20 == layer && !(added[n] && beyondMap[n]))
		{
			Vtx v[4];
			memcpy(v, &mem_b[(LIST_QUAD + n * 96) & RAM_MASK], sizeof(v));
			if (std::fabs(side ? v[0].x - q[2].x : v[2].x - q[0].x) < 2.f && v[0].y < q[1].y - 1.f && v[1].y > q[0].y + 1.f && v[0].u < v[2].u)	// (u: a mirrored one does not count)
				return true;
		}
	for (int o = 0; o < 5; o++)
		if ((s32)rd32(ANIM_SLOT + o * 20) >= 0)
		{
			Vtx v[4];
			memcpy(v, &mem_b[(ANIM_QUAD + o * 96) & RAM_MASK], sizeof(v));
			if (std::fabs(side ? v[0].x - q[2].x : v[2].x - q[0].x) < 2.f && std::fabs(v[0].y - q[0].y) < 2.f)
				return true;
		}
	return false;
}
// Animated scenery follows its layer: where the layer's map ends, continue it the same way as the tiles
static void findAnimEdges()
{
	againN = 0;
	for (int s = 0; s < 5; s++)
	{
		if ((s32)rd32(ANIM_SLOT + s * 20) < 0)
			continue;
		int layer = -1;
		for (int i = 0; i < 9 && layer < 0; i++)
			if ((int)rd32(ANIM_REC + i * 64) == s)
				layer = rd32(ANIM_REC + i * 64 + 4) & 3;
		if (layer < 0 || layer > 2)
			continue;
		Vtx q[4], m[4];
		memcpy(q, &mem_b[(ANIM_QUAD + s * 96) & RAM_MASK], sizeof(q));
		int before = -1;
		if (q[0].x > MARGIN_L && q[0].x <= 0.5f)
		{	// the game lets a piece go once it is left of 0: draw the one before this from its picture
			bool there = false;
			for (int o = 0; o < 5; o++)
				if (o != s && (s32)rd32(ANIM_SLOT + o * 20) >= 0)
				{
					Vtx v[4];
					memcpy(v, &mem_b[(ANIM_QUAD + o * 96) & RAM_MASK], sizeof(v));
					there = there || (std::fabs(v[2].x - q[0].x) < 2.f && std::fabs(v[0].y - q[0].y) < 2.f);
				}
			const int id = there ? -1 : idBeside(s, 0, edge[layer].l && q[0].x >= edge[layer].lx + 1.f && q[0].x < edge[layer].lx + 64.f);
			before = id < 0 ? -1 : spareFor(ANIM_KEY + id);
			if (before >= 0)
				again[againN++] = { s, 0, before + 1 };
		}
		if (before < 0 && edge[layer].l && std::fabs(q[0].x - edge[layer].lx) < 12.f && !goesOn(layer, q, 0) && mirrored(q, 0, m))
		{
			if (rd16(STAGE) == 0)	// Mission 1's grass leans to one side: mirrored it would show
			{
				again[againN++] = { s, 0, -1 };
				again[againN++] = { s, 0, -2 };
			}
			else
				again[againN++] = { s, 0, 0 };
		}
		if (!edge[layer].r && q[2].x >= 639.5f && q[2].x < MARGIN_R && !goesOn(layer, q, 1, false))
		{	// no slot was free for the next one yet (the water of Mission 3's boss), or it still waits left of the picture (the water of stage 13's
			// tunnel: under it stands a tile of the map with other water, which is no next piece)
			const int id = idBeside(s, 1, false), next = id < 0 ? -1 : spareFor(ANIM_KEY + id);
			if (next >= 0)
				again[againN++] = { s, 1, next + 1 };
		}
		if (edge[layer].r && std::fabs(q[2].x - edge[layer].rx) < 12.f && !goesOn(layer, q, 1) && mirrored(q, 1, m))
			again[againN++] = { s, 1, 0 };
	}
}
static void animLoopLeft(Sh4Context *ctx)
{
	const u32 sp = ctx->r[15];
	if (!replay)
	{
		findAnimEdges();
		if (againN == 0)
			return;
		replay = true;
		replayPtr = rd32(sp);
		beginFree();
	}
	else if (againN == 0)
	{
		replay = false;
		WriteMem32(sp, replayPtr);
		endFree();
		return;
	}
	const Again a = again[--againN];
	replaySlot = a.slot;
	const u32 quad = ANIM_QUAD + a.slot * 96;
	memcpy(replayKeep, &mem_b[quad & RAM_MASK], 96);
	Vtx m[4];
	bool draw;
	if (a.pic > 0 || a.pic == -1)
	{
		memcpy(m, replayKeep, sizeof(m));
		const float w = m[2].x - m[0].x;
		for (Vtx& v : m)
			v.x += a.side ? w : -w;
		draw = true;
		if (a.pic > 0)
		{
			patchedAt = rd32(rd32(0x8C406C10) + a.slot * 12 + 8) + 4;
			patchedWas = rd32(patchedAt);
			WriteMem32(patchedAt, (patchedWas & ~0x1FFFFFu) | (SPARE_VRAM + (a.pic - 1) * TILE_BYTES) >> 3);
		}
	}
	else
		draw = mirrored((const Vtx *)replayKeep, a.side, m);
	if (draw && a.pic == -2)
		for (int k = 0; k < 2; k++)
		{
			const float t = 12.f / (m[2 + k].x - m[k].x);
			m[k].x = m[2 + k].x - 12.f;
			m[k].u = m[2 + k].u + (m[k].u - m[2 + k].u) * t;
			m[k].col &= 0xFFFFFF;
		}
	for (Vtx& v : m)
		v.z *= a.pic == -2 ? 1.0003f : 1.0002f;	// (in front of the art beyond the map's end)
	if (draw)
		for (int i = 0; i < 24; i++)
			WriteMem32(quad + i * 4, ((const u32 *)m)[i]);
	WriteMem32(sp, ANIM_SLOT + a.slot * 20);
	WriteMem32(sp + 4, a.slot);
	ctx->pc = 0x8C0CDA5C;	// draw this slot once more
}

#include "ms6_half.inc"

static const u32 HOOKS[] = { 0x8C012508, 0x8C05E940, 0x8C0794FE, 0x8C011D4C, 0x8C0C9BDC, 0x8C0CAC74, 0x8C0CB84C, 0x8C0CBF88, 0x8C0CC18C, 0x8C0CC1C6,
		0x8C0D13A6, 0x8C0D1628, 0x8C0D164C, 0x8C0D19D8, 0x8C0D19EA, 0x8C0D1A24, 0x8C0D1A66, 0x8C05E740, 0x8C05E7A6, 0x8C05E836, 0x8C05E87C, 0x8C05E8A4, 0x8C05E8F2,
		0x8C0CCE18, 0x8C0CCE66, 0x8C0CDAA4, 0x8C0CDAB8, 0x8C073970, 0x8C0664E0, 0x8C05E4D2, 0x8C076D60, 0x8C07713C, 0x8C0B2AA2, 0x8C0B2930, 0x8C0D4C7C, 0x8C068C20, 0x8C0690FC };

static void boxKind(Sh4Context *ctx, bool item);
static void hook(u32 pc, Sh4Context *ctx)
{
	if (pc == 0x8C0B2AA2 || pc == 0x8C0B2930) { if (ms6_box_on) boxKind(ctx, pc == 0x8C0B2930); return; }
	if (pc == 0x8C0D4C7C) { if (ms6_box_on) ctx->pc = ctx->pr; return; }	// (the frames only the viewer's switches draw)
	if (!on)	// 4:3: the halfway pictures only note what is drawn
	{
		if (pc == 0x8C012508) half::quad(ctx->r[4], ctx->r[5]);
		else if (pc == 0x8C05E940 || pc == 0x8C0794FE) half::object(ctx->r[4]);
		else if (pc == 0x8C0D13A6) half::owners[(rd16(0x8C3BB9DE) + 1) & 2047] = half::now;
		return;
	}
	const u32 sp = ctx->r[15];
	switch (pc)
	{
	case 0x8C012508: if (ms6half.on) half::quad(ctx->r[4], ctx->r[5]); break;
	case 0x8C05E940:
	case 0x8C0794FE: if (ms6half.on) half::object(ctx->r[4]); break;
	case 0x8C0C9BDC:	// tile list emptied
		memset(added, 0, sizeof(added));
		memset(edge, 0, sizeof(edge));
		ends.layer = -1;
		clockNow++;
		// animated scenery: take a slot (8C0CCA84) and keep it (8C0CCD0C) up to the margin's end instead of 640
		if (fullArea)
		{
			widenShots();
			widenWalk();
		}
		for (u32 a : { 0x8C0CCABCu, 0x8C0CCD80u })
			if (const u32 v = rd32(a), end = ms6_wide_width() == 768 ? 0x44300000 : 0x443AC000; v != end && (v == 0x44200000 || v == 0x443AC000 || v == 0x44300000))	// 640 (or a save's 747, 704)
				WriteMem32(a, end);
		for (u32 a : { 0x8C2E9D4Cu, 0x8C2E9D54u })	// Mission 1's boss: a plain brown block in the front layer's map, right of what 4:3 ever shows (columns 4 and 5 of its first row)
			if (rd32(a) != ~1u)
				WriteMem32(a, ~1u);	// as the map's other empty places
		break;
	case 0x8C068C20:
	case 0x8C0690FC: if (fullArea) leftScreen(ctx); break;
	case 0x8C0CAC74: tileTested(ctx, 152, true); break;
	case 0x8C0CB84C:
	case 0x8C0CBF88: tileTested(ctx, 144, false); break;
	case 0x8C011D4C: keepPicture(ctx); break;
	case 0x8C0CC1C6: unpatch(); endFree(); break;
	case 0x8C0CC18C:	// one turn of the tile drawing loop
	{
		unpatch();
		if (rd32(sp) == 0)
			finishLayer();
		const u32 n = rd32(sp);
		const bool mine = n < (u32)LIST_MAX && added[n];
		freeIf(mine);
		if (mine && borrowed[n])
		{	// this turn uses a kept picture: another address in the slot's texture word
			patchedAt = rd32(rd32(0x8C406110) + rd32(LIST_SLOT + n * 4) * 12 + 8) + 4;
			patchedWas = rd32(patchedAt);
			WriteMem32(patchedAt, (patchedWas & ~0x1FFFFFu) | (SPARE_VRAM + (borrowed[n] - 1) * TILE_BYTES) >> 3);
		}
		break;
	}
	case 0x8C0D13A6:
		if (ms6half.on)
			half::owners[(rd16(0x8C3BB9DE) + 1) & 2047] = half::now;
		pieceTested(ctx);
		break;
	case 0x8C0D164C:	// one turn of the sprite drawing loop
		if (slotSwapped)
		{
			WriteMem32(sp + 8, slotKeep);
			WriteMem32(0x8C6E83F8, drawnKeep);
		}
		slotSwapped = false;
		freeIf(pieceAt(0x8C3BA9D8, rd32(sp + 12)));
		if (rd32(sp + 12) == 0)
		{
			extraSlot = 2047;
			ownPieces = 0;
		}
		if (freeRun)
		{	// small texture slots from the far end, so the game's own pieces keep theirs
			slotSwapped = true;
			slotKeep = rd32(sp + 8);
			WriteMem32(sp + 8, extraSlot--);
			drawnKeep = rd32(0x8C6E83F8);
		}
		else
			ownPieces++;
		break;
	// the depth of a piece comes from its number in the list: leave the added ones out of the count
	case 0x8C0D19D8:
		turnKeep = rd32(sp + 12);
		WriteMem32(sp + 12, freeRun ? ownPieces : ownPieces - 1);
		break;
	case 0x8C0D19EA:
	case 0x8C0D1A24:
		if (turnKeep != ~0u)
			WriteMem32(sp + 12, turnKeep);
		turnKeep = ~0u;
		break;
	case 0x8C0D1A66:
		if (slotSwapped)
		{
			WriteMem32(sp + 8, slotKeep);
			WriteMem32(0x8C6E83F8, drawnKeep);
		}
		slotSwapped = false;
		endFree();
		break;
	// sorting the sprite list by priority
	case 0x8C05E740:
	case 0x8C05E836: freeIf(pieceAt(0x8C3BA9D8, rd32(sp + 8196))); break;
	case 0x8C05E8A4: freeIf(pieceAt(0x8C3BB9E0, rd32(sp + 8196))); break;
	case 0x8C0CCE18:	// loading one animated scenery picture
	{
		const u32 slot = rd32(0x8C406CD0 + rd32(sp) * 4), x = rd32(ANIM_SLOT + slot * 20 + 4);
		float f; memcpy(&f, &x, 4);
		freeIf(slot < 5 && f >= 640.f);
		break;
	}
	case 0x8C0CDAA4:
		if (replay)
		{
			unpatch();
			for (int i = 0; i < 24; i++)
				WriteMem32(ANIM_QUAD + replaySlot * 96 + i * 4, replayKeep[i]);
			WriteMem32(sp + 4, 4);
		}
		break;
	case 0x8C0CDAB8: animLoopLeft(ctx); break;
	case 0x8C073970: if (fullArea) walkBox(ctx); break;
	case 0x8C0664E0: if (fullArea) cameraInput(ctx); break;
	case 0x8C076D60: if (fullArea) floorsNear(ctx); break;
	case 0x8C07713C: if (fullArea) floorObjectCell(ctx); break;
	case 0x8C05E4D2: if (fullArea) floorCell(ctx); break;
	default: endFree(); break;	// a loop was left
	}
}

// --- Sides of the 2D screens (select, ranking) --------------------------------------------
// ta_vtx.cpp hands over the screen's quads (a 640 wide picture, texel for texel, RGB565, in video memory); the new parts are made the same way
// as a level's end and take four of the spare places. One picture per side and 256 lines: right side in its left half, left side in its right half.
// --- Hit boxes: which kind a box is ------------------------------------------------------
// The game's own viewer (switches 8C386938) calls 8C0B2AA2 (object, four halfwords x y w h, color) for each box while it tests it. We note the
// box and leave its own lines out. What can be hit: object +90 leads to its box, whose second halfword is the side (1 players, 2 the rest). What hits: byte 11 of
// its box says which sides it can hit. An empty box starts with 8000.
static void boxKind(Sh4Context *ctx, bool item)
{
	const u32 from = ctx->pr, o = ctx->r[4], at = ctx->r[5], sp = ctx->r[15];
	if (!item) ctx->pc = from;	// (nothing is drawn by the game)
	if (rd16(at) == 0x8000 || ms6_box_count >= 256)
		return;
	int kind;
	if (item)	// 8C0B2930 (item, its box, player): does it meet the player's box
	{
		if (ctx->r[6] & 1) return;	// (asked again for the second player)
		kind = 4;
	}
	else if (from == 0x8C0B2344 || (from >= 0x8C0B2344 && from < 0x8C0B2374))
	{
		const u16 hits = rd16(rd32(sp + 8) + 10);
		if ((hits & 0xFF) == 0)
			return;	// (no harm in it: a soldier looking whether somebody is near enough for the knife)
		kind = hits >> 8 & 1 ? 1 : 3;
	}
	else if (from == 0x8C0B8D66)
		kind = 4;	// (an item's own box)
	else if (from == 0x8C0B2866)
	{
		if (ctx->r[6] == 0xFF0000FF && rd16(at + 8) != 0x8000)
			return;	// the room around several boxes: those follow
		const u32 b = rd32(o + 0x90);
		if (b >> 24 != 0x8C || rd16(b) == 0)
			return;	// (its first word: what can be hit at all; 0 in the grass's 96 x 96 places)
		kind = rd16(b + 2) & 1 ? 0 : 2;
	}
	else if (from == 0x8C096A5C)
		return;	// (where a Slug with somebody in it takes items; where it can be hit comes from its own box)
	else if (from == 0x8C0B0CB0)
		return;	// (bodies that others stand on or run against)
	else if (ctx->r[6] == 0xFFFFFFFF)
		kind = 3;
	else
		kind = 0;	// a Slug's
	int x = (s16)rd16(at), y = (s16)rd16(at + 2), w = (s16)rd16(at + 4), h = (s16)rd16(at + 6);
	const u8 turned = mem_b[(o + 0x24) & RAM_MASK];
	if (turned & 1) x = -x, w = -w;
	if (turned & 2) y = -y, h = -h;
	const u32 place = rd32(o + 0x88);
	x += (s16)(rd32(place + 20) >> 16) - (s16)(rd32(0x8C3F56B0) >> 16);
	y += (s16)(rd32(place + 24) >> 16) - (s16)(rd32(0x8C3F56B4) >> 16);
	// (as its line drawing 8C0D4C7C puts them: 320 x 240 dots, the height counted from the bottom)
	ms6_box[ms6_box_count++] = { kind, 2 * std::min(x, x + w), 480 - 2 * std::max(y, y + h), 2 * std::max(x, x + w), 480 - 2 * std::min(y, y + h) };
}
constexpr int MENU_KEY = 1 << 22, MENU_SPARE = SPARE_MAX - 4;
struct MenuArt { u64 hash; u32 used; std::vector<u8> pics[4]; };
static std::vector<MenuArt> menuArt;
static u32 menuTurn = 1000, menuMade[2];
static u32 menuSide(const std::vector<Ms6MenuQuad>& quads, int top, int height, int side, int row)
{
	u64 h = height;
	for (const Ms6MenuQuad& q : quads)
		h = XXH64(&vram[q.addr & VRAM_MASK], TILE_BYTES, h) + (u64)(q.x * 31 + q.y * 1009 + q.u * 7 + q.v * 13);
	menuTurn++;
	size_t i = 0;
	while (i < menuArt.size() && menuArt[i].hash != h)
		i++;
	if (i == menuArt.size())
	{
		// Only walls can be carried on. A painted picture (game over) stays 4:3, whole and in the middle, between black sides
		static const u64 WALLS[] = { 0x14a997f574f57f07ull, 0xa33e73a5a8fd2f1cull };	// mode and soldier select; ranking (checksums of the pictures)
		const bool wall = getenv("MS6_WALLS") != nullptr || std::find(std::begin(WALLS), std::end(WALLS), h) != std::end(WALLS);
		if (!wall)
		{
			static u64 said;
			if (log() && said != h)
				printf("WSTILL %016llx\n", (unsigned long long)h);
			said = h;
			return 1;
		}
		if (menuTurn - menuMade[1] < 40)	// a picture that keeps changing: no time for it
			return 0;
		menuMade[1] = menuMade[0];
		menuMade[0] = menuTurn;
		if (menuArt.size() >= 12)
		{
			i = 0;
			for (size_t k = 1; k < menuArt.size(); k++)
				if (menuArt[k].used < menuArt[i].used)
					i = k;
		}
		else
			menuArt.push_back({});
		MenuArt& m = menuArt[i];
		m = { h, menuTurn, {} };
		const auto t0 = std::chrono::steady_clock::now();
		std::vector<const u8 *> cells(320 * (height / 2), nullptr);
		for (const Ms6MenuQuad& q : quads)
			for (int y = 0; y < q.h / 2; y++)
				for (int x = 0; x < q.w / 2; x++)
				{
					const u8 *p = &vram[q.addr & VRAM_MASK];
					cells[(y + (q.y - top) / 2) * 320 + x + q.x / 2] = p + p[2048 + ms6ext::tw(x + q.u / 2) * 2 + ms6ext::tw(y + q.v / 2)] * 8;
				}
		if (std::find(cells.begin(), cells.end(), nullptr) == cells.end())
			for (int sd = 0; sd < 2; sd++)
			{
				ms6ext::Maker k;
				k.load(320, height / 2, sd, [&](int x, int y) { return cells[y * 320 + x]; });
				k.solve();
				for (int r = 0; r * 256 < height; r++)
					m.pics[sd * 2 + r] = k.picture(r);
			}
		if (log())
			printf("WMENU %016llx made in %d ms\n", (unsigned long long)h, (int)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
	}
	MenuArt& m = menuArt[i];
	m.used = menuTurn;
	const int n = side * 2 + row, id = MENU_KEY + ((int)(h & 0xfffff) << 2) + n;
	if (m.pics[n].empty())
		return 0;
	Spare& s = spare[MENU_SPARE + n];
	const u32 to = SPARE_VRAM + (MENU_SPARE + n) * TILE_BYTES;
	if (s.id != id)
		WriteMemBlock_nommu_ptr(0xA4000000 | to, (const u32 *)m.pics[n].data(), TILE_BYTES);
	s = { id, clockNow };
	return to;
}
}	// namespace ms6wide

u32 ms6_wide_menu_side(const std::vector<Ms6MenuQuad>& quads, int top, int height, int side, int row) { return ms6wide::menuSide(quads, top, height, side, row); }
void ms6_wide_reset() { ms6wide::pauseArt(); if (ms6wide::on) ms6wide::loaded(); }	// (video memory is emptied too)
void ms6_wide_loaded() { if (ms6wide::on) ms6wide::loaded(); }
void ms6_wide_stop() { ms6wide::stopArt(); }
void ms6_wide_enable(bool v)
{
	const char *a = getenv("MS6_AREA");
	ms6wide::fullArea = a == nullptr || strcmp(a, "original") != 0;
	ms6wide::on = v;
}
// display list size the game did not ask for (keeps the render-done interrupt at its original time)
u32 ms6_wide_extra_ta_bytes()
{
	if (ms6wide::on)
		ms6wide::prepareArt();
	if (ms6half.on)
		ms6wide::half::work();
	const u32 v = ms6wide::freeTaBytes;
	ms6wide::freeTaBytes = 0;
	return v;
}
