#include "game_picture.hpp"
#include "gunrun_screen.hpp"
#include "gunrun_state.hpp"

#include <arisa/provider/audio/absent.hpp>
#include <arisa/provider/horizon/console.hpp>
#include <arisa/provider/horizon/horizon_factory.hpp>
#include <arisa/runtime/application.hpp>
#include <arisa/runtime/root.hpp>

#include <switch.h>

#include <cstdio>
#include <string>

#ifdef GUNRUN_PGO_GENERATE
void dump_profiles(int socket);
#endif

namespace {

void early_log(const std::string& msg) {
  std::fprintf(stderr, "%s\n", msg.c_str());
  std::fflush(stderr);
  svcOutputDebugString(msg.c_str(), msg.size());
#ifdef GUNRUN_SD_LOGGING
  if (FILE* f = std::fopen("sdmc:/switch/gunrun/gunrun.log", "a")) {
    std::fprintf(f, "%s\n", msg.c_str());
    std::fclose(f);
  }
#endif
}

auto run_gunrun() -> int {
  socketInitializeDefault();
  [[maybe_unused]] const int nxlink = nxlinkStdio();
  early_log("[gunrun-nx] booting Arisa HorizonProviderFactory");

  arisa::provider::AbsentAudioProvider absent_audio;
  arisa::provider::Providers overrides{};
  overrides.audio = std::ref(static_cast<arisa::provider::AudioProvider&>(absent_audio));
  auto factory =
      arisa::provider::horizon::HorizonProviderFactory::create(overrides);
  if (!factory.has_value()) {
    early_log(std::string{"[gunrun-nx] HorizonProviderFactory failed: "} +
              factory.error().explanation());
    socketExit();
    return 1;
  }
  early_log("[gunrun-nx] factory ready");

  const auto gpu = factory->stock_gpu<arisa::provider::horizon::Deko3dGpu>();
  if (!gpu.has_value()) {
    early_log("[gunrun-nx] no deko3d GPU");
    socketExit();
    return 1;
  }
  auto video = gunrun_nx::GamePicture::create(gpu->get());
  if (!video.has_value()) {
    early_log(std::string{"[gunrun-nx] GamePicture failed: "} +
              video.error());
    socketExit();
    return 1;
  }
  early_log("[gunrun-nx] picture ready");

  gunrun_nx::GunRunController controller{std::move(*video)};
  early_log("[gunrun-nx] controller ready");

  auto app = arisa::runtime::Application::create(
      *factory, gunrun_nx::GunRunScreen{controller});
  if (!app.has_value()) {
    early_log(std::string{"[gunrun-nx] Arisa Application::create failed: "} +
              app.error().explanation());
    socketExit();
    return 1;
  }
  early_log("[gunrun-nx] Arisa app ready, entering loop");

  auto ran = app->run_until([&](arisa::runtime::Root&) {
    if (!appletMainLoop()) {
      return true;
    }
    return controller.tick();
  });
  if (!ran.has_value()) {
    early_log(std::string{"[gunrun-nx] Arisa frame failed: "} +
              ran.error().explanation());
  }

#ifdef GUNRUN_PGO_GENERATE
  if (nxlink >= 0) dump_profiles(nxlink);
#endif
  appletSetAutoSleepDisabled(false);
  socketExit();
  return 0;
}

} // namespace

// Arisa recommends a generous UI thread stack on Switch (8 MB)
extern "C" {
u32 __nx_applet_type = AppletType_Default;
}

auto main() -> int {
  Thread ui_thread{};
  int result = 0;
  struct Runner {
    int* out;
  } runner{&result};
  auto entry = [](void* arg) {
    *static_cast<Runner*>(arg)->out = run_gunrun();
  };
  if (R_SUCCEEDED(threadCreate(&ui_thread, entry, &runner, nullptr,
                               8 * 1024 * 1024, 0x2C, -2))) {
    threadStart(&ui_thread);
    threadWaitForExit(&ui_thread);
    threadClose(&ui_thread);
    return result;
  }
  return run_gunrun();
}
