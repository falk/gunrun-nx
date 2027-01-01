#include "shade6.h"
#include "menu6.h"
#if __has_include("slug_hdr_menu.h")
#define MS6_HDR	
#endif
#include "shading.h"
#define MS6_HALF_SIZE	// (its own xBRZ and ScaleFX)
#include "slug_shader_list.h"
#include "slug_shader_names.h"
#include <memory>
namespace {
neogecomp::ShaderList list; neogecomp::Border border; std::unique_ptr<port::Shading> shading; SDL_Window *window; bool vsync, hadLayer, plainWindow; std::function<SDL_Window *(bool)> remake;
struct Ours { SDL_GLContext was = SDL_GL_GetCurrentContext(); SDL_Window *in = SDL_GL_GetCurrentWindow(); ~Ours() { SDL_GL_MakeCurrent(in, was); } };	// (the game draws in a context of its own: back to it after each call)
#ifdef MS6_HDR
bool hdr() { return list.hdr.Use(); }
void close() { Ours ours; shading.reset(); }
// HDR and Vulkan show the picture in a plain window (the game's own OpenGL then lives in the small hidden one)
bool openPlain(bool light, std::string &why) {
	window = remake(true); plainWindow = true;
	Ours ours; shading = std::make_unique<port::Shading>(); shading->framesPerSecond = 59.8266f; hadLayer = false;
	if (light) shading->keepLast = getenv("SLUG_HDR_DUMP") != nullptr;
	const bool open = shading->Open(window, why, light ? &list.hdr.look : nullptr, list.Vulkan()); if (open) shading->SetVsync(vsync); if (open && light) list.Opened(*shading);
	return open;
}
#endif
bool again_;
void followOnce(bool again) {
	const bool wanted = list.Wanted(); bool plain = false;
#ifdef MS6_HDR
	for (int i = 0; i < 3; i++) {	// (HDR, else Vulkan, else OpenGL)
		const bool light = hdr(), vulkan = (light || wanted) && list.Vulkan(); plain = light || vulkan;
		if (shading && (shading->Hdr() != light || shading->Vulkan() != vulkan || shading->Broken())) close();
		if (!plain || shading) break;
		std::string why; if (openPlain(light, why)) break;
		if (light) list.hdr.Refuse(why); else list.RefuseVulkan(why);
		close(); plain = false;
	}
	if (!plain && plainWindow) { window = remake(false); plainWindow = false; }
#endif
	Ours ours;
	if (!wanted && !border.Value() && !plain) { shading.reset(); return; }
	if (!shading) {
		shading = std::make_unique<port::Shading>(); shading->framesPerSecond = 59.8266f; std::string why; hadLayer = false;
		if (!shading->Open(window, why)) { fprintf(stderr, "shader: %s\n", why.c_str()); list.problem = "No shader: " + why; shading.reset(); return; }
		shading->SetVsync(vsync);
	}
	if (wanted) list.LoadInto(*shading, again); else shading->LoadList({});
#ifdef MS6_HDR
	if (wanted && shading->Vulkan() && !list.Vulkan()) again_ = true;	// (a preset Vulkan can't draw: all of them by OpenGL)
#endif
}
void follow(bool again) { again_ = false; followOnce(again); if (again_) followOnce(false); }
}
void shade6read(const std::string &settings, SDL_Window *w, bool v, std::function<SDL_Window *(bool)> r) {
	window = w; vsync = v; remake = r; if (settings.empty()) return;
	list.open = [] { return shading.get(); }; list.follow = follow; list.chosen = [](int) {};
	list.Read(settings); border.Read(settings); list.border = &border;
#ifdef MS6_HDR
	list.hdr.window = [] { return port::Shading::Native(window); }; if (list.hdr.On()) list.hdr.Ask();
#endif
	follow(false);
}
void shade6vsync(bool on) { if (vsync == on) return; vsync = on; Ours ours; if (shading) shading->SetVsync(on); }
void shade6behind(const uint32_t *under, int w, int h, const uint32_t *game, int gw, int gh, const SDL_FRect &at) {
#ifdef MS6_HDR
	if (shading && shading->Hdr()) shading->SetUnder(under, w, h, game, gw, gh, at);
#endif
}
bool shade6on() {
#ifdef MS6_HDR
	if (window && (list.hdr.Poll(shading && shading->Hdr() && shading->Broken()) || list.Poll(shading.get()))) follow(false), list.stale = true;
#endif
	if (window && border.Value() && !shading) follow(false); return shading != nullptr; }
void shade6show(const uint32_t *px, int w, int h, const SDL_FRect &where, bool shaded, const std::vector<uint32_t> *layer, int ww, int wh) {
	Ours ours;
	if (layer) shading->SetWindowLayer(layer->data(), ww, wh, true); else if (hadLayer) shading->SetWindowLayer(nullptr, 0, 0);
	hadLayer = layer != nullptr;
	shading->Show(px, w, h, where, shaded, 0, false); if (shaded) list.Drawn();
}
// For --window-shot: the window as it was shown
void shade6keep(bool on) { if (shading && shading->keepLast != on) shading->Wait(), shading->keepLast = on; }
bool shade6last(std::vector<uint32_t> &out, int &w, int &h) { return shading && shading->ReadBack(out, w, h); }
// A border only with 4:3, or beside a wide picture on a wider screen, and Picture size on Normal; plain black otherwise. The choice stays (the row's words: slug_border.h)
const std::vector<uint32_t> *shade6border(const SDL_FRect &at, int ww, int wh, bool &changed) {
	static bool shown; const bool fits = !set6(S_INTEGER) && (set6(S_SHAPE) == 2 || neogecomp::Border::Beside(at.x, ww)), turned = fits != shown; shown = border.fits = fits; if (turned) list.stale = true; if (!fits) { changed = turned; return nullptr; }
	changed = turned | border.Frame(at.x, at.y, at.w, at.h, ww, wh, false); return border.pixels.empty() ? nullptr : &border.pixels; }
bool shade6under(const uint32_t *px, int w, int h, int ow, int oh, std::vector<uint32_t> &out) { if (!shading) return false; Ours ours; const bool ok = shading->Through(px, w, h, ow, oh, out); if (ok) list.Drawn(); return ok; }
std::string shade6problem() { std::string p; p.swap(list.problem); return p; }
void shade6pages(recomp::MenuConfig &mc) { list.Pages(mc); }
void shade6rows(recomp::MenuConfig &mc, recomp::Menu &menu, size_t row) { list.Rows(mc, menu, row); }
bool shade6stale() { return list.stale; }
void shade6refresh(recomp::MenuConfig &mc, bool opening) { list.Refresh(mc, opening); }
bool shade6command(int id) { return list.Command(id); }
void shade6reset() { list.Reset(); border.Choose(0); }
void shade6draw(const recomp::Menu &menu, uint32_t *px, int w, int h) { neogecomp::DrawMenuBeside(menu, px, w, h); }
std::vector<std::string> shade6names() { return neogecomp::SlugShaderNames(); }
std::string shade6words() { return neogecomp::SlugShaderFeature().description; }
