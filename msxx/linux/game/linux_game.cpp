// See windows.h
#include "../windows.h"

#include <fcntl.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <crt_externs.h>
#include <sys/sysctl.h>
#endif

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include <rex/filesystem.h>
#include <rex/runtime.h>

namespace rex::ui { bool KeyHeld(int windows_key); int ScreenSize(bool height); }  // (window_gtk.cpp; on the Mac window_sdl.cpp)

int GetAsyncKeyState(int key) { return rex::ui::KeyHeld(key) ? 0x8000 : 0; }
int GetSystemMetrics(int what) { return rex::ui::ScreenSize(what == SM_CYSCREEN); }
bool SetEnvironmentVariableA(const char* name, const char* value) { return !(value ? setenv(name, value, 1) : unsetenv(name)); }
int _putenv_s(const char* name, const char* value) { return setenv(name, value, 1); }
unsigned GetCurrentProcessId() { return unsigned(getpid()); }

namespace {
// This program, and the words it was started with
std::filesystem::path Self() {
#if defined(__APPLE__) || defined(__ANDROID__)
  return rex::filesystem::GetExecutablePath();
#else
  std::error_code none;
  return std::filesystem::read_symlink("/proc/self/exe", none);
#endif
}
std::vector<std::string> Words() {
#ifdef __APPLE__
  return {*_NSGetArgv(), *_NSGetArgv() + *_NSGetArgc()};
#else
  std::ifstream in("/proc/self/cmdline", std::ios::binary);
  const std::string all((std::istreambuf_iterator<char>(in)), {});
  std::vector<std::string> words;
  for (size_t at = 0; at < all.size();) {
    const size_t end = std::min(all.find('\0', at), all.size());
    words.push_back(all.substr(at, end - at));
    at = end + 1;
  }
  return words;
#endif
}
// Ended, but whoever started it hasn't asked yet
bool Zombie(int process) {
#ifdef __APPLE__
  int what[] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, process};
  kinfo_proc info{};
  size_t size = sizeof(info);
  return !sysctl(what, 4, &info, &size, nullptr, 0) && size && info.kp_proc.p_stat == SZOMB;
#else
  std::ifstream in("/proc/" + std::to_string(process) + "/stat");  // "pid (name) Z"
  std::string line;
  std::getline(in, line);
  const size_t at = line.rfind(") ");
  return at != line.npos && at + 2 < line.size() && line[at + 2] == 'Z';
#endif
}
// Starts a program that lives on by itself (its parent is gone at once: nobody has to wait for it)
bool Start([[maybe_unused]] std::vector<std::string> words) {
#ifdef __ANDROID__
  return false;  // (the app starts the game again: StartAgain, metalslugxx_menu.cpp)
#else
  std::vector<char*> argv;
  for (std::string& w : words) argv.push_back(w.data());
  argv.push_back(nullptr);
  const pid_t child = fork();
  if (child < 0) return false;
  if (!child) {
    if (const pid_t second = fork(); second) _exit(second < 0);
    setsid();
    if (const long most = sysconf(_SC_OPEN_MAX); most > 0) for (int f = 3; f < std::min(most, 4096l); ++f) close(f);
    execvp(argv[0], argv.data());
    _exit(127);
  }
  int state = 0;
  waitpid(child, &state, 0);
  return WIFEXITED(state) && !WEXITSTATUS(state);
#endif
}
void Put(const std::filesystem::path& from, wchar_t* to, unsigned size) {
  const std::wstring w = from.wstring();
  if (size) to[w.copy(to, size - 1)] = 0;
}
}  // namespace

const wchar_t* GetCommandLineW() { return L""; }
bool CreateProcessW(const wchar_t*, wchar_t*, void*, void*, bool, DWORD, void*, const wchar_t*, STARTUPINFOW*, PROCESS_INFORMATION*) {
  std::vector<std::string> words = Words();
  const auto self = Self();
  if (self.empty() || words.empty()) return false;
  words[0] = self.string();
  return Start(std::move(words));
}
HANDLE OpenProcess(DWORD, bool, DWORD process) { return process > 1 ? reinterpret_cast<HANDLE>(uintptr_t(process)) : nullptr; }
bool CloseHandle(HANDLE) { return true; }
DWORD WaitForSingleObject(HANDLE handle, DWORD ms) {
  const int process = int(reinterpret_cast<uintptr_t>(handle));
  for (DWORD i = 0; i < ms / 50; ++i) {
    if (kill(process, 0) && errno == ESRCH) return 0;
    if (Zombie(process)) return 0;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  return 258;
}

unsigned GetModuleFileNameW(void*, wchar_t* name, unsigned size) {
  const auto self = Self();
  Put(self, name, size);
  return self.empty() ? 0 : unsigned(std::wcslen(name));
}
int MultiByteToWideChar(unsigned, unsigned, const char* from, int, wchar_t* to, int size) {
  Put(std::filesystem::path(reinterpret_cast<const char8_t*>(from)), to, unsigned(size));
  return int(std::wcslen(to)) + 1;
}
unsigned GetFullPathNameW(const wchar_t* name, unsigned size, wchar_t* full, wchar_t**) {
  std::error_code none;
  Put(std::filesystem::absolute(name, none), full, size);
  return unsigned(std::wcslen(full));
}
void* ShellExecuteW(void*, const wchar_t*, const wchar_t* folder, const wchar_t*, const wchar_t*, int) {
#ifdef __APPLE__
  constexpr char kOpen[] = "/usr/bin/open";
#else
  constexpr char kOpen[] = "xdg-open";
#endif
  return Start({kOpen, std::filesystem::path(folder).string()}) ? reinterpret_cast<void*>(uintptr_t(33)) : nullptr;
}

// The tests' controls and records (metalslugxx_test.h, metalslugxx_proof.cpp) are not in the Linux game.
namespace metalslugxx {
void ProofStart(const std::string&, const std::string&) {}
void ProofStep(rex::Runtime*) {}
}  // namespace metalslugxx
