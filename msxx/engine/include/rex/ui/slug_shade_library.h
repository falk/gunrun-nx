// SPDX-License-Identifier: GPL-3.0-only
// Why librashader.dll didn't load, in words that help the player. Windows only says that something wasn't found, which
// may also be a file the library itself needs. Short, for the menu, which also cuts a message at " (".
#pragma once
#ifdef _WIN32
#include <string>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace slug {
// folder: where librashader.dll belongs, with its last backslash
inline std::string WhyNoShaderLibrary(const std::wstring &folder) {
    if (GetFileAttributesW((folder + L"librashader.dll").c_str()) == INVALID_FILE_ATTRIBUTES) {
        return "librashader.dll is missing. Your antivirus may have removed it.";
    }
    for (const wchar_t *file : {L"VCRUNTIME140.dll", L"VCRUNTIME140_1.dll", L"MSVCP140.dll"}) {
        if (HMODULE there = LoadLibraryW(file)) {
            FreeLibrary(there);
        } else {
            return "Install Microsoft's Visual C++ Redistributable x64.";
        }
    }
    return "Windows can't load librashader.dll. Unpack GunRun again.";
}
} // namespace slug
#endif
