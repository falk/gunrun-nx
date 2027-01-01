#include <rex/ui/d3d12/d3d12_hdr.h>

#include <windows.h>
#include <wrl/client.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ui/d3d12/d3d12_util.h>

#include "../hdr/hdr_shaders.h"
#include "../hdr/slug_hdr.h"

REXCVAR_DECLARE(bool, screen_vsync);
REXCVAR_DEFINE_STRING(hdr, "false", "UI/Presenter", "Show the picture in HDR10 if the screen can: false, subtle, true");
REXCVAR_DEFINE_INT32(hdr_peak, 1000, "UI/Presenter", "HDR: the brightest, in nits").range(100, 10000);
REXCVAR_DEFINE_INT32(hdr_paper, 0, "UI/Presenter", "HDR: a plain white, in nits; 0: what the system uses").range(0, 1000);
REXCVAR_DEFINE_INT32(hdr_contrast, 5, "UI/Presenter", "HDR: 0 to 10, 5 as made").range(0, 10);
REXCVAR_DEFINE_BOOL(hdr_wide, false, "UI/Presenter", "HDR: stronger colours");
static bool HdrOn() { return REXCVAR_GET(hdr) != "false"; }

namespace rex::ui {
namespace {
std::mutex g_lock;
std::string g_trouble, g_file;  // (g_file: a test's picture is wanted there)
std::atomic<bool> g_shown{false};
void Say(const std::string& what) {
  std::lock_guard guard(g_lock);
  if (g_trouble == what) return;
  g_trouble = what;
  if (!what.empty()) REXLOG_INFO("HDR: the normal picture: {}", what);
}
}  // namespace
std::string HdrTrouble() {
  std::lock_guard guard(g_lock);
  return HdrOn() ? g_trouble : std::string();
}
bool HdrShown() { return g_shown; }
bool CaptureHdr(std::string file) {
  if (!g_shown) return false;
  { std::lock_guard guard(g_lock); g_file = file; }
  for (int i = 0; i < 500; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    std::lock_guard guard(g_lock);
    if (g_file.empty()) return true;
  }
  return false;
}
}  // namespace rex::ui

namespace rex::ui::d3d12 {
using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;

struct D3D12Hdr::Impl {
  std::unique_ptr<slughdr::Presenter> shows;
  // whether to try
  slughdr::Offer offer = slughdr::Offer::Unknown;
  bool asked = false, refused = false;
  Clock::time_point polled{}, lost_at{};
  std::string why;
  // drawing
  ID3D12Device* made_for = nullptr;
  ComPtr<ID3D12RootSignature> root;
  ComPtr<ID3D12PipelineState> pipeline;
  ComPtr<ID3D12DescriptorHeap> targets, views;
  ComPtr<ID3D12Resource> out, menu, read;
  uint32_t width = 0, height = 0, menu_width = 0, menu_height = 0;
  D3D12_PLACED_SUBRESOURCE_FOOTPRINT place{};
  bool menu_drawn = false, converted = false;
  ComPtr<ID3D12Resource> before[2];  // (tests: the picture and the menu's layer as they were, for scripts/hdrcheck.py)

  slughdr::Look Look() const {
    slughdr::Look l;
    l.peak = float(REXCVAR_GET(hdr_peak));
    l.paper = REXCVAR_GET(hdr_paper) ? float(REXCVAR_GET(hdr_paper)) : slughdr::UsualPaper();
    l.contrast = REXCVAR_GET(hdr_contrast);
    l.wide = REXCVAR_GET(hdr_wide);
    l.subtle = REXCVAR_GET(hdr) == "subtle";
    return l;
  }
  static void Turn(ID3D12GraphicsCommandList* list, ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, from, to};
    list->ResourceBarrier(1, &b);
  }
  bool Make(ID3D12Device* device) {
    if (made_for == device) return pipeline != nullptr;
    made_for = device;
    D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 0, 0, 0};
    D3D12_ROOT_PARAMETER p[2]{};
    p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    p[0].DescriptorTable = {1, &range};
    p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    p[1].Constants = {0, 0, 8};
    p[0].ShaderVisibility = p[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC sig{2, p, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ComPtr<ID3DBlob> blob, error;
    static const auto serialize = reinterpret_cast<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"d3d12.dll"), "D3D12SerializeRootSignature")));
    if (!serialize || FAILED(serialize(&sig, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &error)) ||
        FAILED(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root)))) return false;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.pRootSignature = root.Get();
    d.VS = {ui::hdr::kHdr_vs, sizeof(ui::hdr::kHdr_vs)};
    d.PS = {ui::hdr::kHdr_ps, sizeof(ui::hdr::kHdr_ps)};
    d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.NumRenderTargets = 1;
    d.RTVFormats[0] = DXGI_FORMAT_R10G10B10A2_UNORM;
    d.SampleDesc.Count = 1;
    D3D12_DESCRIPTOR_HEAP_DESC h{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 2, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
    D3D12_DESCRIPTOR_HEAP_DESC v{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 2, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
    return SUCCEEDED(device->CreateDescriptorHeap(&h, IID_PPV_ARGS(&targets))) &&
           SUCCEEDED(device->CreateDescriptorHeap(&v, IID_PPV_ARGS(&views))) &&
           SUCCEEDED(device->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&pipeline)));
  }
  D3D12_CPU_DESCRIPTOR_HANDLE Target(ID3D12Device* device, int i) const {
    auto h = targets->GetCPUDescriptorHandleForHeapStart();
    h.ptr += SIZE_T(i) * device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    return h;
  }
  static bool Texture(ID3D12Device* device, uint32_t w, uint32_t h, DXGI_FORMAT format, D3D12_RESOURCE_STATES state, ComPtr<ID3D12Resource>& to) {
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = w;
    d.Height = h;
    d.DepthOrArraySize = d.MipLevels = 1;
    d.Format = format;
    d.SampleDesc.Count = 1;
    d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE clear{};
    clear.Format = format;
    return SUCCEEDED(device->CreateCommittedResource(&util::kHeapPropertiesDefault, D3D12_HEAP_FLAG_NONE, &d, state, &clear,
                                                     IID_PPV_ARGS(to.ReleaseAndGetAddressOf())));
  }
};

D3D12Hdr::D3D12Hdr() : impl_(std::make_unique<Impl>()) {}
D3D12Hdr::~D3D12Hdr() { g_shown = false; }

bool D3D12Hdr::Wanted(void* window) {
  Impl& m = *impl_;
  if (!HdrOn()) {
    m.asked = m.refused = false;
    m.why.clear();
    return false;
  }
  const auto now = Clock::now();
  if (!m.asked || (now - m.polled > std::chrono::seconds(m.shows ? 1 : 3))) {
    m.polled = now;
    // (while it is shown, only a change of the screen is looked at)
    if (!m.asked || !m.shows || slughdr::OfferStale(window)) {
      const slughdr::Offer before = m.offer;
      m.offer = slughdr::Offered(window);
      if (!m.asked || m.offer != before) m.refused = false;
    }
    m.asked = true;
  }
  const bool can = m.offer == slughdr::Offer::Yes || m.offer == slughdr::Offer::Unknown;
  if (m.offer == slughdr::Offer::No) Say("This screen has no HDR, so the picture is the normal one.");
  else if (m.offer == slughdr::Offer::SwitchedOff)
    Say("This screen has HDR, but it's switched off in Windows (Settings, System, Display). Until it's on, the picture is the normal one.");
  else if (m.refused)
    Say("HDR couldn't be used: " + m.why + ". The picture is the normal one. On a Steam Deck it needs the OLED model, Game Mode, and HDR on in Steam's Display settings.");
  else Say("");
  return can && !m.refused;
}

bool D3D12Hdr::Open(void* window) {
  Impl& m = *impl_;
  Close();
  auto shows = slughdr::MakePresenter();
  if (!shows->Open(window, m.why)) {
    m.refused = true;
    return false;
  }
  m.shows = std::move(shows);
  g_shown = true;
  REXLOG_INFO("HDR: the picture goes to the screen as HDR10");
  return true;
}

void D3D12Hdr::Close() {
  Impl& m = *impl_;
  if (m.shows && m.shows->lost) {  // (gone twice within a few seconds: not until something changes)
    const auto now = Clock::now();
    if (now - m.lost_at < std::chrono::seconds(5)) {
      m.refused = true;
      m.why = "the screen stopped taking it";
    }
    m.lost_at = now;
  }
  m.shows.reset();
  m.out.Reset();
  m.menu.Reset();
  m.read.Reset();
  m.width = m.height = m.menu_width = m.menu_height = 0;
  m.menu_drawn = m.converted = false;
  g_shown = false;
}
bool D3D12Hdr::IsOpen() const { return impl_->shows != nullptr; }
bool D3D12Hdr::Lost() const { return impl_->shows && impl_->shows->lost; }

bool D3D12Hdr::BeginMenu(ID3D12Device* device, ID3D12GraphicsCommandList* list, uint32_t width, uint32_t height, DXGI_FORMAT format,
                         D3D12_CPU_DESCRIPTOR_HANDLE& target) {
  Impl& m = *impl_;
  if (!m.Make(device)) return false;
  if (!m.menu || m.menu_width != width || m.menu_height != height) {  // (each picture is done before the next begins)
    if (!Impl::Texture(device, width, height, format, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, m.menu)) return false;
    m.menu_width = width;
    m.menu_height = height;
    device->CreateRenderTargetView(m.menu.Get(), nullptr, m.Target(device, 1));
  }
  Impl::Turn(list, m.menu.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
  target = m.Target(device, 1);
  const float none[4] = {};
  list->ClearRenderTargetView(target, none, 0, nullptr);
  m.menu_drawn = true;
  return true;
}

bool D3D12Hdr::Convert(ID3D12Device* device, ID3D12GraphicsCommandList* list, ID3D12Resource* back, uint32_t width, uint32_t height) {
  Impl& m = *impl_;
  const bool with_menu = m.menu_drawn;
  m.menu_drawn = m.converted = false;
  if (with_menu) Impl::Turn(list, m.menu.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
  bool fine = m.Make(device);
  if (fine && (!m.out || m.width != width || m.height != height)) {
    fine = Impl::Texture(device, width, height, DXGI_FORMAT_R10G10B10A2_UNORM, D3D12_RESOURCE_STATE_COPY_SOURCE, m.out);
    if (fine) {
      device->CreateRenderTargetView(m.out.Get(), nullptr, m.Target(device, 0));
      const D3D12_RESOURCE_DESC d = m.out->GetDesc();
      UINT64 size = 0;
      device->GetCopyableFootprints(&d, 0, 1, 0, &m.place, nullptr, nullptr, &size);
      D3D12_RESOURCE_DESC b;
      util::FillBufferResourceDesc(b, size, D3D12_RESOURCE_FLAG_NONE);
      fine = SUCCEEDED(device->CreateCommittedResource(&util::kHeapPropertiesReadback, D3D12_HEAP_FLAG_NONE, &b, D3D12_RESOURCE_STATE_COPY_DEST,
                                                       nullptr, IID_PPV_ARGS(m.read.ReleaseAndGetAddressOf())));
    }
    m.width = fine ? width : 0;
    m.height = fine ? height : 0;
  }
  if (!fine) {
    Impl::Turn(list, back, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
    return false;
  }
  auto view = m.views->GetCPUDescriptorHandleForHeapStart();
  device->CreateShaderResourceView(back, nullptr, view);
  view.ptr += device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
  D3D12_SHADER_RESOURCE_VIEW_DESC none{};
  none.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  none.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
  none.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
  none.Texture2D.MipLevels = 1;
  device->CreateShaderResourceView(with_menu ? m.menu.Get() : nullptr, &none, view);
  Impl::Turn(list, back, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
  Impl::Turn(list, m.out.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
  const auto target = m.Target(device, 0);
  list->OMSetRenderTargets(1, &target, TRUE, nullptr);
  const D3D12_VIEWPORT port{0, 0, float(width), float(height), 0, 1};
  const D3D12_RECT all{0, 0, LONG(width), LONG(height)};
  list->RSSetViewports(1, &port);
  list->RSSetScissorRects(1, &all);
  list->SetPipelineState(m.pipeline.Get());
  list->SetGraphicsRootSignature(m.root.Get());
  ID3D12DescriptorHeap* heap = m.views.Get();
  list->SetDescriptorHeaps(1, &heap);
  list->SetGraphicsRootDescriptorTable(0, m.views->GetGPUDescriptorHandleForHeapStart());
  const slughdr::Numbers n(m.Look());
  const float c[8] = {n.paper, n.own, n.peak, n.gamma, n.elbow, n.offset, n.wide, with_menu ? 1.0f : 0.0f};
  list->SetGraphicsRoot32BitConstants(1, 8, c, 0);
  list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  list->DrawInstanced(3, 1, 0, 0);
  Impl::Turn(list, m.out.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
  bool test;
  { std::lock_guard guard(g_lock); test = !g_file.empty(); }
  for (int i = 0; i < 2; ++i) {
    m.before[i].Reset();
    ID3D12Resource* of = i ? m.menu.Get() : back;
    if (!test || (i && !with_menu)) continue;
    D3D12_RESOURCE_DESC b;
    util::FillBufferResourceDesc(b, UINT64(m.place.Footprint.RowPitch) * height, D3D12_RESOURCE_FLAG_NONE);
    if (FAILED(device->CreateCommittedResource(&util::kHeapPropertiesReadback, D3D12_HEAP_FLAG_NONE, &b, D3D12_RESOURCE_STATE_COPY_DEST,
                                               nullptr, IID_PPV_ARGS(&m.before[i])))) continue;
    Impl::Turn(list, of, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_TEXTURE_COPY_LOCATION to{}, from{};
    to.pResource = m.before[i].Get();
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint = m.place;
    to.PlacedFootprint.Footprint.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    from.pResource = of;
    list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    Impl::Turn(list, of, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
  }
  Impl::Turn(list, back, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_PRESENT);
  D3D12_TEXTURE_COPY_LOCATION to{}, from{};
  to.pResource = m.read.Get();
  to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
  to.PlacedFootprint = m.place;
  from.pResource = m.out.Get();
  from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
  list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
  m.converted = true;
  return true;
}

void D3D12Hdr::Show() {
  Impl& m = *impl_;
  if (!m.converted || !m.shows) return;
  std::string file;
  { std::lock_guard guard(g_lock); file = g_file; }
  m.shows->keep = !file.empty();
  m.shows->vsync = REXCVAR_GET(screen_vsync);
  void* data = nullptr;
  const D3D12_RANGE range{0, SIZE_T(m.place.Footprint.RowPitch) * m.height};
  if (FAILED(m.read->Map(0, &range, &data))) return;
  if (uint32_t* to = m.shows->Begin(int(m.width), int(m.height))) {
    for (uint32_t y = 0; y < m.height; ++y)
      std::memcpy(to + size_t(y) * m.width, static_cast<const uint8_t*>(data) + size_t(y) * m.place.Footprint.RowPitch, size_t(m.width) * 4);
    m.shows->End(m.Look());
  }
  const D3D12_RANGE wrote{0, 0};
  m.read->Unmap(0, &wrote);
  if (!file.empty() && !m.shows->kept.empty()) {  // (tests: size, then the numbers as the surface has them)
    if (FILE* f = std::fopen(file.c_str(), "wb")) {
      const uint32_t size[2] = {uint32_t(m.shows->keptWidth), uint32_t(m.shows->keptHeight)};
      std::fwrite(size, 4, 2, f);
      std::fwrite(m.shows->kept.data(), 4, m.shows->kept.size(), f);
      for (auto& b : m.before) {
        void* old = nullptr;
        if (!b || FAILED(b->Map(0, nullptr, &old))) continue;
        for (uint32_t y = 0; y < m.height; ++y) std::fwrite(static_cast<const uint8_t*>(old) + size_t(y) * m.place.Footprint.RowPitch, 4, m.width, f);
        b->Unmap(0, &wrote);
      }
      std::fclose(f);
    }
    m.shows->kept.clear();
    std::lock_guard guard(g_lock);
    g_file.clear();
  }
}
}  // namespace rex::ui::d3d12
