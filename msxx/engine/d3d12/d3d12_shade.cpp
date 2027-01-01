#include <rex/ui/d3d12/d3d12_shade.h>
#include <rex/ui/shades.h>
#include <rex/ui/slug_shade_library.h>

#include <windows.h>
#include <wrl/client.h>
#include <d3d11on12.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <thread>
#include <tuple>
#include <unordered_map>

#define LIBRA_RUNTIME_D3D11  // (its Direct3D 12 part needs dxcompiler.dll, which is not in Windows)
#include <rex/ui/d3d12/librashader.h>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/options.h>

namespace rex::ui {
namespace {
std::mutex g_lock;
std::condition_variable g_there;
std::atomic<bool> g_wanted{false};
std::vector<uint8_t> g_pixels;
uint32_t g_width = 0, g_height = 0;
bool g_done = false;

std::mutex g_list_lock;
std::vector<Shade> g_list;
std::vector<ShadeState> g_states;
std::vector<std::tuple<std::string, std::string, float>> g_values;  // to be set
uint32_t g_number = 0, g_made = 0;
bool g_again = false;
PicturePlace g_place;
std::vector<uint32_t> g_layers[2];  // the game's scene, everything else
int g_layer_width = 0, g_layer_height = 0;
uint32_t g_layer_number = 0;
}  // namespace
uint32_t SetShades(std::vector<Shade> shades, bool again) {
  std::lock_guard lock(g_list_lock);
  g_list = std::move(shades);
  g_again |= again;
  g_values.clear();
  return ++g_number;
}
bool ShadesDone(uint32_t number, std::vector<ShadeState>& states) {
  std::lock_guard lock(g_list_lock);
  if (g_made != number) return false;
  states = g_states;
  return true;
}
void SetShadeValue(const std::string& key, const std::string& name, float value) {
  std::lock_guard lock(g_list_lock);
  g_values.emplace_back(key, name, value);
}
bool ShownPlace(PicturePlace& place) {
  std::lock_guard lock(g_list_lock);
  place = g_place;
  return place.width > 0;
}
void SetWindowLayers(std::vector<uint32_t> scene, std::vector<uint32_t> other, int width, int height) {
  std::lock_guard lock(g_list_lock);
  g_layers[0] = std::move(scene);
  g_layers[1] = std::move(other);
  g_layer_width = width;
  g_layer_height = height;
  ++g_layer_number;
}
bool CaptureShaded(std::vector<uint8_t>& pixels, uint32_t& width, uint32_t& height) {
  std::unique_lock lock(g_lock);
  g_done = false;
  g_wanted = true;
  const bool got = g_there.wait_for(lock, std::chrono::seconds(5), [] { return g_done; });
  g_wanted = false;
  if (!got) return false;
  pixels.swap(g_pixels);
  width = g_width;
  height = g_height;
  return true;
}
}  // namespace rex::ui

namespace rex::ui::d3d12 {
using Microsoft::WRL::ComPtr;
namespace {
struct Library {
  PFN_libra_instance_abi_version abi_version = nullptr;
  PFN_libra_preset_create preset_create = nullptr;
  PFN_libra_preset_get_runtime_params params_get = nullptr;
  PFN_libra_preset_free_runtime_params params_free = nullptr;
  PFN_libra_d3d11_filter_chain_set_param set_param = nullptr;
  PFN_libra_d3d11_filter_chain_get_param get_param = nullptr;
  PFN_libra_d3d11_filter_chain_create chain_create = nullptr;
  PFN_libra_d3d11_filter_chain_frame chain_frame = nullptr;
  PFN_libra_d3d11_filter_chain_free chain_free = nullptr;
  PFN_libra_error_write error_write = nullptr;
  PFN_libra_error_free_string error_free_string = nullptr;
  PFN_libra_error_free error_free = nullptr;
};
std::string g_no_library = "librashader.dll is another version. Unpack GunRun again.";
const Library* Open() {
  static const Library* const library = []() -> const Library* {
    static Library l;
    wchar_t exe[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    HMODULE dll = LoadLibraryW((std::filesystem::path(exe).parent_path() / L"librashader.dll").c_str());
    if (!dll) {
      g_no_library = slug::WhyNoShaderLibrary((std::filesystem::path(exe).parent_path() / L"").wstring());
      REXLOG_ERROR("shader: {}", g_no_library);
      return nullptr;
    }
    bool all = true;
    const auto take = [&](auto& f, const char* name) {
      f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(GetProcAddress(dll, name));
      all &= f != nullptr;
    };
    take(l.abi_version, "libra_instance_abi_version");
    take(l.preset_create, "libra_preset_create");
    take(l.params_get, "libra_preset_get_runtime_params");
    take(l.params_free, "libra_preset_free_runtime_params");
    take(l.set_param, "libra_d3d11_filter_chain_set_param");
    take(l.get_param, "libra_d3d11_filter_chain_get_param");
    take(l.chain_create, "libra_d3d11_filter_chain_create");
    take(l.chain_frame, "libra_d3d11_filter_chain_frame");
    take(l.chain_free, "libra_d3d11_filter_chain_free");
    take(l.error_write, "libra_error_write");
    take(l.error_free_string, "libra_error_free_string");
    take(l.error_free, "libra_error_free");
    if (!all || l.abi_version() != LIBRASHADER_CURRENT_ABI) {
      REXLOG_ERROR("shader: librashader.dll is another version, or has no Direct3D 11");
      return nullptr;
    }
    return &l;
  }();
  return library;
}
std::string Message(const Library& l, libra_error_t error) {  // "" = no error; frees it
  if (!error) return "";
  char* text = nullptr;
  std::string s = l.error_write(error, &text) == 0 && text ? text : "failed";
  if (text) l.error_free_string(&text);
  l.error_free(&error);
  return s;
}
}  // namespace
}  // namespace rex::ui::d3d12
namespace rex::ui {
bool ShadesAvailable(std::string& why) {
  if (d3d12::Open()) return true;
  why = d3d12::g_no_library;
  return false;
}
}  // namespace rex::ui
namespace rex::ui::d3d12 {
namespace {
// The game's own pixels: the scene is drawn three times as large, its middle column block on the picture's middle.
constexpr char kPixels[] = R"(
Texture2D<float4> t : register(t0);
float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }
float4 ps(float4 p : SV_Position) : SV_Target {
  uint w, h;
  t.GetDimensions(w, h);  // 1280 wide: they begin at column 1; its middle 1152 (16:10): at column 0
  return float4(t.Load(int3(int2(p.xy) * 3 + int2(w % 3 ? 2 : 1, 1), 0)).rgb, 1);
}
)";
// The menus are drawn in finer lines than the scene: 360 of them, each out of two
constexpr char kMenu[] = R"(
Texture2D<float4> t : register(t0);
float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }
float4 ps(float4 p : SV_Position) : SV_Target {
  int3 q = int3(int2(p.xy) * 2, 0);
  return float4((t.Load(q).rgb + t.Load(q + int3(1, 0, 0)).rgb + t.Load(q + int3(0, 1, 0)).rgb + t.Load(q + int3(1, 1, 0)).rgb) / 4, 1);
}
)";
// The layer over the window
constexpr char kLayer[] = R"(
Texture2D<float4> t : register(t0);
float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }
float4 ps(float4 p : SV_Position) : SV_Target { return t.Load(int3(p.xy, 0)); }
)";
constexpr DXGI_FORMAT kSmall = DXGI_FORMAT_R8G8B8A8_UNORM, kLarge = DXGI_FORMAT_B8G8R8A8_UNORM;
}  // namespace

struct D3D12Shade::Impl {
  struct Link {
    Shade shade;
    std::string problem;
    libra_d3d11_filter_chain_t chain = nullptr;
    size_t frames = 0;
    std::vector<ShadeParameter> parameters;
    // what it draws into, all but the last
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    ComPtr<ID3D11RenderTargetView> target;
    uint32_t width = 0, height = 0;
  };
  std::vector<Link> links;
  uint32_t number = 0;
  // Direct3D 11 on the presenter's own queue: the shader's work is sent before the list that shows its picture.
  ComPtr<ID3D11Device> device11;
  ComPtr<ID3D11DeviceContext> context11;
  ComPtr<ID3D11On12Device> on12;
  ComPtr<ID3D11Resource> small11, large11;
  ComPtr<ID3D11ShaderResourceView> small11_view;
  ComPtr<ID3D11RenderTargetView> large11_view;
  ComPtr<ID3D12CommandAllocator> allocators[8];
  uint64_t used[8] = {};
  ComPtr<ID3D12GraphicsCommandList> first;
  uint64_t guest_frames = 0;
  ComPtr<ID3D12RootSignature> root;
  ComPtr<ID3D12PipelineState> pipeline, menu;  // the scene; the menus
  ComPtr<ID3D12DescriptorHeap> views, targets;
  uint32_t view_next = 0;
  ComPtr<ID3D12Resource> small, large, readback;
  uint32_t small_w = 0, small_h = 0, large_w = 0, large_h = 0;
  uint32_t copy_w = 0, copy_h = 0;
  bool copied = false;
  std::vector<std::pair<uint64_t, ComPtr<IUnknown>>> old;  // in use on the graphics card until then

  // the layer
  ComPtr<ID3D12PipelineState> layer_pipeline;
  ComPtr<ID3D12DescriptorHeap> layer_views;
  ComPtr<ID3D12Resource> layers[2];
  uint32_t layer_number = 0, layer_next = 0;
  int layer_width = 0, layer_height = 0;

  static void Free(Link& link) {
    if (link.chain) Message(*Open(), Open()->chain_free(&link.chain));
    link.chain = nullptr;
  }
  ~Impl() { for (Link& link : links) Free(link); }

  bool Any() const { return std::any_of(links.begin(), links.end(), [](const Link& l) { return l.chain != nullptr; }); }
  void Load(ID3D12Device* device, ID3D12CommandQueue* queue, Link& link) {
    const Library* l = Open();
    if (!l) {
      link.problem = g_no_library;
      return;
    }
    libra_shader_preset_t preset = nullptr;
    link.problem = Message(*l, l->preset_create(link.shade.file.c_str(), &preset));
    if (!link.problem.empty()) return;
    libra_preset_param_list_t list{};
    if (Message(*l, l->params_get(&preset, &list)).empty()) {
      for (uint64_t i = 0; i < list.length; ++i) {
        const auto& p = list.parameters[i];
        if (!p.name || std::any_of(link.parameters.begin(), link.parameters.end(), [&](const ShadeParameter& had) { return had.name == p.name; })) continue;
        link.parameters.push_back({p.name, p.description ? p.description : "", p.initial, p.minimum, p.maximum, p.step});
      }
      l->params_free(list);
    }
    filter_chain_d3d11_opt_t o{};
    o.version = LIBRASHADER_CURRENT_VERSION;
    link.problem = Open11(device, queue) ? Message(*l, l->chain_create(&preset, device11.Get(), &o, &link.chain)) : "no Direct3D 11";
    if (link.problem.empty() && !Prepare(device)) link.problem = "the first pass could not be made", Free(link);
    if (!link.problem.empty()) {
      link.parameters.clear();
      REXLOG_ERROR("shader: {}: {}", link.shade.file, link.problem);
      return;
    }
    for (ShadeParameter& p : link.parameters) {
      float v = p.initial;
      if (Message(*l, l->get_param(&link.chain, p.name.c_str(), &v)).empty()) p.initial = v;
    }
    REXLOG_INFO("shader: {}", link.shade.file);
  }
  // A new list, and new values
  void Follow(ID3D12Device* device, ID3D12CommandQueue* queue) {
    std::vector<Shade> want;
    std::vector<std::tuple<std::string, std::string, float>> values;
    bool again = false;
    uint32_t now;
    {
      std::lock_guard lock(g_list_lock);
      now = g_number;
      if (now != number) want = g_list, again = std::exchange(g_again, false);
      else values.swap(g_values);
    }
    if (now != number) {
      std::vector<Link> old_links;
      old_links.swap(links);
      for (const Shade& shade : want) {
        const auto had = std::find_if(old_links.begin(), old_links.end(), [&](const Link& l) { return l.shade.key == shade.key && l.shade.file == shade.file; });
        if (!again && had != old_links.end()) {
          links.push_back(std::move(*had));
          old_links.erase(had);
        } else {
          links.emplace_back();
        }
        links.back().shade = shade;
      }
      if (context11) context11->ClearState();
      for (Link& link : old_links) Free(link);
      for (Link& link : links) if (!link.chain && link.problem.empty()) Load(device, queue, link);
      number = now;
      Tell();
    }
    for (const auto& [key, name, value] : values)
      for (Link& link : links)
        if (link.chain && link.shade.key == key)
          if (const std::string why = Message(*Open(), Open()->set_param(&link.chain, name.c_str(), value)); !why.empty()) REXLOG_WARN("shader: {} = {}: {}", name, value, why);
  }
  void Tell() {
    std::lock_guard lock(g_list_lock);
    g_states.clear();
    for (const Link& link : links) g_states.push_back({link.shade.key, link.shade.file, link.problem, link.parameters});
    g_made = number;
  }
  bool Middle(Link& link, uint32_t w, uint32_t h) {
    if (link.texture && link.width == w && link.height == h) return true;
    link.view.Reset();
    link.target.Reset();
    link.texture.Reset();
    D3D11_TEXTURE2D_DESC d{};
    d.Width = w;
    d.Height = h;
    d.MipLevels = d.ArraySize = 1;
    d.Format = kSmall;
    d.SampleDesc.Count = 1;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    if (FAILED(device11->CreateTexture2D(&d, nullptr, &link.texture)) || FAILED(device11->CreateShaderResourceView(link.texture.Get(), nullptr, &link.view)) ||
        FAILED(device11->CreateRenderTargetView(link.texture.Get(), nullptr, &link.target))) return false;
    link.width = w;
    link.height = h;
    return true;
  }
  bool Open11(ID3D12Device* device, ID3D12CommandQueue* queue) {
    if (on12) return true;
    HMODULE dll = LoadLibraryW(L"d3d11.dll");
    const auto create = dll ? reinterpret_cast<PFN_D3D11ON12_CREATE_DEVICE>(GetProcAddress(dll, "D3D11On12CreateDevice")) : nullptr;
    IUnknown* queues[] = {queue};
    return create && SUCCEEDED(create(device, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, queues, 1, 0, &device11, &context11, nullptr)) &&
           SUCCEEDED(device11.As(&on12));
  }
  bool Prepare(ID3D12Device* device) {
    if (layer_pipeline) return true;
    HMODULE dll = LoadLibraryW(L"d3dcompiler_47.dll");
    const auto compile = dll ? reinterpret_cast<pD3DCompile>(GetProcAddress(dll, "D3DCompile")) : nullptr;
    HMODULE d3d = GetModuleHandleW(L"d3d12.dll");
    const auto serialize = d3d ? reinterpret_cast<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(GetProcAddress(d3d, "D3D12SerializeRootSignature")) : nullptr;
    if (!compile || !serialize) return false;
    ComPtr<ID3DBlob> vs, ps, blob, text;
    if (FAILED(compile(kPixels, sizeof kPixels - 1, nullptr, nullptr, nullptr, "vs", "vs_5_0", 0, 0, &vs, &text)) ||
        FAILED(compile(kPixels, sizeof kPixels - 1, nullptr, nullptr, nullptr, "ps", "ps_5_0", 0, 0, &ps, &text))) return false;
    D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0};
    D3D12_ROOT_PARAMETER parameter{};
    parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameter.DescriptorTable = {1, &range};
    parameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    const D3D12_ROOT_SIGNATURE_DESC desc{1, &parameter, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    if (FAILED(serialize(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &text)) ||
        FAILED(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root)))) return false;
    D3D12_DESCRIPTOR_HEAP_DESC heap{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 8, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
    if (FAILED(device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&views)))) return false;
    heap = {D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 2, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
    if (FAILED(device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&targets)))) return false;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
    p.pRootSignature = root.Get();
    p.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    p.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    p.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    p.SampleMask = UINT_MAX;
    p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    p.NumRenderTargets = 1;
    p.RTVFormats[0] = kSmall;
    p.SampleDesc.Count = 1;
    if (FAILED(device->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&pipeline)))) return false;
    ps.Reset();
    if (FAILED(compile(kMenu, sizeof kMenu - 1, nullptr, nullptr, nullptr, "ps", "ps_5_0", 0, 0, &ps, &text))) return false;
    p.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    if (FAILED(device->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&menu)))) return false;
    vs.Reset();
    ps.Reset();
    if (FAILED(compile(kLayer, sizeof kLayer - 1, nullptr, nullptr, nullptr, "vs", "vs_5_0", 0, 0, &vs, &text)) ||
        FAILED(compile(kLayer, sizeof kLayer - 1, nullptr, nullptr, nullptr, "ps", "ps_5_0", 0, 0, &ps, &text))) return false;
    heap = {D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 8, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
    if (FAILED(device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&layer_views)))) return false;
    p.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    p.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    p.RTVFormats[0] = kLarge;
    auto& blend = p.BlendState.RenderTarget[0];
    blend.BlendEnable = TRUE;
    blend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
    blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    blend.BlendOp = blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
    blend.DestBlendAlpha = D3D12_BLEND_ONE;
    blend.LogicOp = D3D12_LOGIC_OP_NOOP;
    return SUCCEEDED(device->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&layer_pipeline)));
  }
  D3D12_CPU_DESCRIPTOR_HANDLE Target(ID3D12Device* device, uint32_t i) const {
    auto h = targets->GetCPUDescriptorHandleForHeapStart();
    h.ptr += size_t(i) * device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    return h;
  }
  bool Texture(ID3D12Device* device, ComPtr<ID3D12Resource>& to, uint32_t i, DXGI_FORMAT format, uint32_t w, uint32_t h,
               D3D12_RESOURCE_STATES state, uint64_t submission) {
    if (to) old.push_back({submission, to});
    to.Reset();
    D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = w;
    d.Height = h;
    d.DepthOrArraySize = d.MipLevels = 1;
    d.Format = format;
    d.SampleDesc.Count = 1;
    d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, state, nullptr, IID_PPV_ARGS(&to)))) return false;
    device->CreateRenderTargetView(to.Get(), nullptr, Target(device, i));
    return true;
  }
};

D3D12Shade::D3D12Shade() : impl_(std::make_unique<Impl>()) {}
D3D12Shade::~D3D12Shade() = default;
bool D3D12Shade::WantsPicture() const { return impl_->copied; }

static void Turn(ID3D12GraphicsCommandList* list, ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
  D3D12_RESOURCE_BARRIER b{};
  b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  b.Transition = {r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, from, to};
  list->ResourceBarrier(1, &b);
}

bool D3D12Shade::Draw(ID3D12Device* device, ID3D12CommandQueue* queue, ID3D12GraphicsCommandList* list, ID3D12Resource* guest, ID3D12Resource* back,
                      int32_t x, int32_t y, uint32_t width, uint32_t height, uint64_t submission, uint64_t completed) {
  Impl& s = *impl_;
  std::erase_if(s.old, [&](const auto& o) { return completed >= o.first; });
  s.Follow(device, queue);
  if (!s.Any() || x < 0 || y < 0 || !width || !height) return false;
  const D3D12_RESOURCE_DESC g = guest->GetDesc(), b = back->GetDesc();
  if (g.Height != 720 || uint64_t(x) + width > b.Width || uint64_t(y) + height > b.Height) return false;
  const Library* l = Open();
  const uint32_t part = rex::options::scene ? 3 : 2, w = uint32_t(g.Width / part), h = g.Height / part;
  if (s.small_w != w || s.small_h != h) {
    if (!s.Texture(device, s.small, 0, kSmall, w, h, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, submission)) return false;
    const D3D11_RESOURCE_FLAGS flags{D3D11_BIND_SHADER_RESOURCE};
    s.small_w = 0;
    if (FAILED(s.on12->CreateWrappedResource(s.small.Get(), &flags, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                                             D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, IID_PPV_ARGS(s.small11.ReleaseAndGetAddressOf()))) ||
        FAILED(s.device11->CreateShaderResourceView(s.small11.Get(), nullptr, s.small11_view.ReleaseAndGetAddressOf()))) return false;
    s.small_w = w;
    s.small_h = h;
  }
  if (s.large_w != width || s.large_h != height) {
    if (!s.Texture(device, s.large, 1, kLarge, width, height, D3D12_RESOURCE_STATE_COPY_SOURCE, submission)) return false;
    const D3D11_RESOURCE_FLAGS flags{D3D11_BIND_RENDER_TARGET};
    s.large_w = 0;
    if (FAILED(s.on12->CreateWrappedResource(s.large.Get(), &flags, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COPY_SOURCE,
                                             IID_PPV_ARGS(s.large11.ReleaseAndGetAddressOf()))) ||
        FAILED(s.device11->CreateRenderTargetView(s.large11.Get(), nullptr, s.large11_view.ReleaseAndGetAddressOf()))) return false;
    s.large_w = width;
    s.large_h = height;
  }
  // the scene's own pixels
  const UINT step = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
  const uint32_t slot = s.view_next % 8;  // (more than there can be pictures waiting)
  if (s.used[slot] > completed) return false;
  if (!s.allocators[slot] && FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&s.allocators[slot])))) return false;
  if (FAILED(s.allocators[slot]->Reset())) return false;
  if (s.first ? FAILED(s.first->Reset(s.allocators[slot].Get(), nullptr))
              : FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, s.allocators[slot].Get(), nullptr, IID_PPV_ARGS(&s.first)))) return false;
  s.used[slot] = submission;
  ++s.view_next;
  auto cpu = s.views->GetCPUDescriptorHandleForHeapStart();
  auto gpu = s.views->GetGPUDescriptorHandleForHeapStart();
  cpu.ptr += size_t(slot) * step;
  gpu.ptr += uint64_t(slot) * step;
  device->CreateShaderResourceView(guest, nullptr, cpu);
  Turn(s.first.Get(), s.small.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
  const auto rtv = s.Target(device, 0);
  s.first->OMSetRenderTargets(1, &rtv, TRUE, nullptr);
  const D3D12_VIEWPORT viewport{0, 0, float(w), float(h), 0, 1};
  const D3D12_RECT scissor{0, 0, LONG(w), LONG(h)};
  s.first->RSSetViewports(1, &viewport);
  s.first->RSSetScissorRects(1, &scissor);
  s.first->SetGraphicsRootSignature(s.root.Get());
  s.first->SetPipelineState((rex::options::scene ? s.pipeline : s.menu).Get());
  ID3D12DescriptorHeap* heaps[] = {s.views.Get()};
  s.first->SetDescriptorHeaps(1, heaps);
  s.first->SetGraphicsRootDescriptorTable(0, gpu);
  s.first->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  s.first->DrawInstanced(3, 1, 0, 0);
  Turn(s.first.Get(), s.small.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
  if (FAILED(s.first->Close())) return false;
  ID3D12CommandList* lists[] = {s.first.Get()};
  queue->ExecuteCommandLists(1, lists);
  // the shader
  ID3D11Resource* both[] = {s.small11.Get(), s.large11.Get()};
  s.on12->AcquireWrappedResources(both, 2);
  size_t last = 0;
  for (size_t i = 0; i < s.links.size(); ++i) if (s.links[i].chain) last = i;
  ID3D11ShaderResourceView* in = s.small11_view.Get();
  uint32_t in_w = w, in_h = h;
  bool drawn = false, bad = false;
  for (size_t i = 0; i <= last; ++i) {
    Impl::Link& link = s.links[i];
    if (!link.chain) continue;
    // (the last one draws at the size shown; one before it at a whole multiple of what it is given)
    uint32_t to_w = width, to_h = height;
    if (i != last && link.shade.size >= 0) {
      int times = link.shade.size ? link.shade.size : std::max(link.shade.natural, 1);
      while (times > 1 && (in_w * times > 4096 || in_h * times > 4096 || (!link.shade.size && in_h * times > std::max(height, h * 2)))) --times;
      to_w = in_w * uint32_t(times);
      to_h = in_h * uint32_t(times);
    }
    if (i != last && !s.Middle(link, to_w, to_h)) continue;
    ID3D11RenderTargetView* to = i == last ? s.large11_view.Get() : link.target.Get();
    const libra_viewport_t place{0, 0, to_w, to_h};
    frame_d3d11_opt_t o{};
    o.version = LIBRASHADER_CURRENT_VERSION;
    o.clear_history = link.frames == 0;
    o.frame_direction = 1;
    o.total_subframes = o.current_subframe = 1;
    o.frames_per_second = 60;
    o.frametime_delta = 16;
    o.brightness_nits = 200;
    const std::string why = Message(*l, l->chain_frame(&link.chain, s.context11.Get(), link.frames++, in, to, &place, nullptr, &o));
    s.context11->ClearState();
    if (!why.empty()) {
      REXLOG_ERROR("shader: {}: {}", link.shade.file, why);
      link.problem = why;
      Impl::Free(link);
      bad = true;
      continue;
    }
    drawn = i == last;
    in = link.view.Get();
    in_w = to_w;
    in_h = to_h;
  }
  s.on12->ReleaseWrappedResources(both, 2);
  s.context11->Flush();  // sends it
  if (bad) s.Tell();
  if (!drawn) return false;
  Turn(list, back, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST);
  D3D12_TEXTURE_COPY_LOCATION to{back, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, from{s.large.Get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
  list->CopyTextureRegion(&to, UINT(x), UINT(y), 0, &from, nullptr);
  Turn(list, back, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET);
  return true;
}

bool D3D12Shade::Layer(ID3D12Device* device, ID3D12GraphicsCommandList* list, D3D12_CPU_DESCRIPTOR_HANDLE target, uint32_t width, uint32_t height,
                       int32_t x, int32_t y, uint32_t picture_width, uint32_t picture_height, uint64_t submission, uint64_t completed) {
  Impl& s = *impl_;
  std::vector<uint32_t> fresh[2];
  {
    std::lock_guard lock(g_list_lock);
    g_place = {x, y, int(picture_width), int(picture_height), int(width), int(height)};
    if (s.layer_number != g_layer_number) {
      s.layer_number = g_layer_number;
      s.layer_width = g_layer_width;
      s.layer_height = g_layer_height;
      for (auto& l : s.layers) if (l) s.old.push_back({submission, std::exchange(l, nullptr)});
      for (int i = 0; i < 2; ++i) fresh[i] = std::move(g_layers[i]);
    }
  }
  std::erase_if(s.old, [&](const auto& o) { return completed >= o.first; });
  for (uint32_t i = 0; i < 2; ++i) {
    if (fresh[i].empty() || fresh[i].size() != size_t(s.layer_width) * s.layer_height || !s.Prepare(device)) continue;
    D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT}, up{D3D12_HEAP_TYPE_UPLOAD};
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = UINT64(s.layer_width);
    d.Height = UINT(s.layer_height);
    d.DepthOrArraySize = d.MipLevels = 1;
    d.Format = kSmall;
    d.SampleDesc.Count = 1;
    ComPtr<ID3D12Resource> buffer;
    if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&s.layers[i])))) continue;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT f{};
    UINT64 total = 0;
    device->GetCopyableFootprints(&d, 0, 1, 0, &f, nullptr, nullptr, &total);
    D3D12_RESOURCE_DESC r{};
    r.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    r.Width = total;
    r.Height = r.DepthOrArraySize = r.MipLevels = 1;
    r.SampleDesc.Count = 1;
    r.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    uint8_t* p = nullptr;
    if (FAILED(device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &r, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&buffer))) ||
        FAILED(buffer->Map(0, nullptr, reinterpret_cast<void**>(&p)))) {
      s.layers[i].Reset();
      continue;
    }
    for (int row = 0; row < s.layer_height; ++row) std::memcpy(p + size_t(row) * f.Footprint.RowPitch, &fresh[i][size_t(row) * s.layer_width], size_t(s.layer_width) * 4);
    buffer->Unmap(0, nullptr);
    D3D12_TEXTURE_COPY_LOCATION to{s.layers[i].Get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, from{buffer.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}};
    from.PlacedFootprint = f;
    list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    Turn(list, s.layers[i].Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    s.old.push_back({submission, buffer});
  }
  ID3D12Resource* layer = s.layers[rex::options::scene ? 0 : 1].Get();
  if (!layer || s.layer_width != int(width) || s.layer_height != int(height)) return false;
  const uint32_t slot = s.layer_next++ % 8;
  const UINT step = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
  auto cpu = s.layer_views->GetCPUDescriptorHandleForHeapStart();
  auto gpu = s.layer_views->GetGPUDescriptorHandleForHeapStart();
  cpu.ptr += size_t(slot) * step;
  gpu.ptr += uint64_t(slot) * step;
  device->CreateShaderResourceView(layer, nullptr, cpu);
  list->OMSetRenderTargets(1, &target, TRUE, nullptr);
  const D3D12_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
  const D3D12_RECT scissor{0, 0, LONG(width), LONG(height)};
  list->RSSetViewports(1, &viewport);
  list->RSSetScissorRects(1, &scissor);
  list->SetGraphicsRootSignature(s.root.Get());
  list->SetPipelineState(s.layer_pipeline.Get());
  ID3D12DescriptorHeap* heaps[] = {s.layer_views.Get()};
  list->SetDescriptorHeaps(1, heaps);
  list->SetGraphicsRootDescriptorTable(0, gpu);
  list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  list->DrawInstanced(3, 1, 0, 0);
  return true;
}

void D3D12Shade::Copy(ID3D12Device* device, ID3D12GraphicsCommandList* list, ID3D12Resource* back) {
  Impl& s = *impl_;
  if (g_wanted.exchange(false)) {
    const D3D12_RESOURCE_DESC d = back->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT f{};
    UINT64 total = 0;
    device->GetCopyableFootprints(&d, 0, 1, 0, &f, nullptr, nullptr, &total);
    D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_READBACK};
    D3D12_RESOURCE_DESC r{};
    r.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    r.Width = total;
    r.Height = r.DepthOrArraySize = r.MipLevels = 1;
    r.SampleDesc.Count = 1;
    r.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    s.readback.Reset();
    if (SUCCEEDED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &r, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&s.readback)))) {
      D3D12_TEXTURE_COPY_LOCATION buffer{s.readback.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}};
      buffer.PlacedFootprint = f;
      const D3D12_TEXTURE_COPY_LOCATION from{back, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
      Turn(list, back, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
      list->CopyTextureRegion(&buffer, 0, 0, 0, &from, nullptr);
      Turn(list, back, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
      s.copy_w = uint32_t(d.Width);
      s.copy_h = d.Height;
      s.copied = true;
    }
  }
}

void D3D12Shade::TakePicture() {
  Impl& s = *impl_;
  s.copied = false;
  uint8_t* p = nullptr;
  if (!s.readback || FAILED(s.readback->Map(0, nullptr, reinterpret_cast<void**>(&p)))) return;
  const size_t pitch = (size_t(s.copy_w) * 4 + 255) & ~size_t(255);
  std::lock_guard lock(g_lock);
  g_width = s.copy_w;
  g_height = s.copy_h;
  g_pixels.resize(size_t(g_width) * g_height * 4);
  for (uint32_t y = 0; y < g_height; ++y)
    for (uint32_t x = 0; x < g_width; ++x) {
      const uint8_t* c = p + y * pitch + x * 4;
      uint8_t* t = &g_pixels[(size_t(y) * g_width + x) * 4];
      t[0] = c[2]; t[1] = c[1]; t[2] = c[0]; t[3] = 255;
    }
  s.readback->Unmap(0, nullptr);
  s.readback.Reset();
  g_done = true;
  g_there.notify_all();
}
}  // namespace rex::ui::d3d12
