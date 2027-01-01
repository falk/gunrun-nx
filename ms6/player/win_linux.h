// Linux and macOS: the few Windows calls ms6play.cpp makes, by their own names, so that the file stays as it is (the go-between does the same: go_linux.h)
#pragma once
#if !defined(__linux__) && !defined(__APPLE__)
#error "Linux and macOS only"
#endif
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <dlfcn.h>
#include <string>
#include <sys/resource.h>
#include <sys/stat.h>
#ifdef __APPLE__
#include <climits>
#include <mach-o/dyld.h>
#include <pthread/qos.h>
inline std::string programFile() {
	char at[PATH_MAX], real[PATH_MAX]; uint32_t size = sizeof at; return _NSGetExecutablePath(at, &size) != 0 || !realpath(at, real) ? "" : real;
}
// The program's own folder, or the one its app is in (tools/mac_app.py). SDL_GetBasePath gives an app bundle's Resources folder for a program in it
inline std::string programFolder() {
	std::string s = programFile(); if (s.empty()) return "./";
	if (const size_t app = s.find(".app/Contents/MacOS/"); app != s.npos) s.resize(app);
	return s.substr(0, s.rfind('/') + 1);
}
#else
#include <sys/syscall.h>
#endif
#include <unistd.h>

using HMODULE = void *;
inline HMODULE LoadLibraryA(const char *name) {
	void *l = dlopen(name, RTLD_NOW | RTLD_LOCAL); if (!l) fprintf(stderr, "%s\n", dlerror());	// (which library or name is missing)
	return l;
}
inline void *GetProcAddress(HMODULE from, const char *name) { return dlsym(from, name); }

inline int CreateDirectoryA(const char *name, void *) { return mkdir(name, 0755) == 0; }
inline int DeleteFileA(const char *name) { return unlink(name) == 0; }
constexpr int MOVEFILE_REPLACE_EXISTING = 1;
inline int MoveFileExA(const char *from, const char *to, int) { return rename(from, to) == 0; }	// (always replaces)
inline int MoveFileExW(const char *from, const char *to, int how) { return MoveFileExA(from, to, how); }	// (a path's own letters: bytes here)
inline int _wremove(const char *name) { return remove(name); }
constexpr unsigned INVALID_FILE_ATTRIBUTES = ~0u;
inline unsigned GetFileAttributesA(const char *name) { struct stat s; return stat(name, &s) == 0 ? 0 : INVALID_FILE_ATTRIBUTES; }
inline FILE *_wfopen(const char *name, const wchar_t *how) { char h[8] = {}; for (int i = 0; how[i] && i < 7; i++) h[i] = (char)how[i]; return fopen(name, h); }

// The time of a file, in this place's own time
struct WIN32_FILE_ATTRIBUTE_DATA { time_t ftLastWriteTime; };
struct SYSTEMTIME { time_t raw; int wMonth, wDay, wHour, wMinute; };
constexpr int GetFileExInfoStandard = 0;
inline int GetFileAttributesExA(const char *name, int, WIN32_FILE_ATTRIBUTE_DATA *to) { struct stat s; if (stat(name, &s) != 0) return 0; to->ftLastWriteTime = s.st_mtime; return 1; }
inline void FileTimeToSystemTime(const time_t *from, SYSTEMTIME *to) { to->raw = *from; }
inline void SystemTimeToTzSpecificLocalTime(void *, const SYSTEMTIME *from, SYSTEMTIME *to) {
	tm t = {}; localtime_r(&from->raw, &t); *to = {from->raw, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min};
}

inline void _putenv_s(const char *name, const char *value) { setenv(name, value, 1); }
inline void SetEnvironmentVariableA(const char *name, const char *value) { value ? setenv(name, value, 1) : unsetenv(name); }
inline void SetProcessDPIAware() {}
#ifdef __APPLE__
inline int GetCurrentThread() { return 0; }
inline void SetThreadPriority(int, int) { pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0); }	// (only ever asked for by a thread for itself)
#else
inline int GetCurrentThread() { return (int)syscall(SYS_gettid); }
inline void SetThreadPriority(int thread, int) { setpriority(PRIO_PROCESS, thread, 5); }	// (below normal; Linux keeps this for each thread)
#endif
inline int GetCurrentProcess() { return 0; }
[[noreturn]] inline void TerminateProcess(int, int code) { _exit(code); }
