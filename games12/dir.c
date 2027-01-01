// The player's folder is SLUG_HOME when the launcher starts the game (the saves for this setup). Otherwise it is the
// folder of the program.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <direct.h>

int deck_dir(void) {
    static wchar_t exe[32768];
    DWORD n = GetEnvironmentVariableW(L"SLUG_HOME", exe, 32768);
    if (n && n < 32768) return _wchdir(exe);
    n = GetModuleFileNameW(NULL, exe, 32768);
    if (!n || n >= 32768) return -1;
    wchar_t *s = wcsrchr(exe, L'\\');
    if (!s) return -1;
    *s = 0;
    return _wchdir(exe);
}
#else
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

int deck_dir(void) {
    const char *home = getenv("SLUG_HOME");
    if (home && *home) return chdir(home);
    char exe[PATH_MAX];
#ifdef __APPLE__
    char given[PATH_MAX];
    uint32_t size = sizeof given;
    if (_NSGetExecutablePath(given, &size) || !realpath(given, exe)) return -1;
    // In an app of its own (tools/mac_app.py), it is the folder that app is in.
    char *app = strstr(exe, ".app/Contents/MacOS/");
    if (app) *app = 0;
#else
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n <= 0) return -1;
    exe[n] = 0;
#endif
    char *s = strrchr(exe, '/');
    if (!s) return -1;
    s[s == exe] = 0;
    return chdir(exe);
}
#endif
