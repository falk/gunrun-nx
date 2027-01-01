// The in-game menu (metalslugxx_menu.cpp).
#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include <string>

namespace rex { class Runtime; }
namespace rex::ui { class ImGuiDrawer; class ImmediateDrawer; }

namespace metalslugxx {
struct MenuHost {
  std::function<rex::Runtime*()> runtime;
  std::function<void(std::function<void()>)> ui;  // run on the window's thread
  std::function<void()> close;
  std::function<rex::ui::ImmediateDrawer*()> maker;
  std::function<void(bool)> fullscreen, fps_counter, pointer;  // (pointer: the menu is open)
  rex::ui::ImGuiDrawer* drawer = nullptr;
  // test runs: o opens; u d l r c(onfirm) b(ack) p n (tabs) x (default)
  std::atomic<int> test{0};
  std::mutex lock;
  std::string keys;
  void Test(const std::string& k) { std::lock_guard l(lock); keys += k; test = 1; }
  std::string test_keys() { std::lock_guard l(lock); return std::exchange(keys, {}); }
  MenuHost() = default;
  MenuHost(MenuHost&& o) noexcept
      : runtime(std::move(o.runtime)), ui(std::move(o.ui)), close(std::move(o.close)), maker(std::move(o.maker)),
        fullscreen(std::move(o.fullscreen)), fps_counter(std::move(o.fps_counter)), pointer(std::move(o.pointer)), drawer(o.drawer) {}
};
void LoadOptions();                          // options.txt, before the window opens
void StartMenu(MenuHost host, int shape);
void EndMenu();
bool MenuStep();                             // the game's thread, at every picture and while it is held: true = held
void CrtFocus(void* window, bool here);     // on a CRT: the player goes to another window or comes back
int MenuShape();                             // Screen shape chosen for the next start
void MenuTest(const std::string& keys);
bool MenuShot(const std::string& file);
void StartAgain();
void WaitForOld();
}  // namespace metalslugxx
