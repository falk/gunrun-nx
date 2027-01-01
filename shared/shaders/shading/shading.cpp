// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp's port/shading.cpp.
// Modified by deaconblue5 for GunRun, December 2026.

#include "shading.h"

#include "backdrop.h"
#include "../recomp-common/own_shaders.h"

#ifdef __ANDROID__
#include <dlfcn.h>

#include <filesystem>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <type_traits>
#include <vector>

#define LIBRA_RUNTIME_OPENGL
#include "../third_party/librashader.h"
#include "../common/slug_shade_library.h"
#include "slug_shade_vk.h"
#ifdef __ANDROID__
#include "../../slug_app.h"
#endif

namespace port {

namespace {
    // librashader's functions, from the library beside the program (opened once, the first time a shader is asked for)
    struct Library {
        PFN_libra_instance_abi_version abi_version;
        PFN_libra_preset_create preset_create;
        PFN_libra_preset_free preset_free;
        PFN_libra_gl_filter_chain_create chain_create;
        PFN_libra_gl_filter_chain_frame chain_frame;
        PFN_libra_gl_filter_chain_free chain_free;
        PFN_libra_error_write error_write;
        PFN_libra_error_free_string error_free_string;
        PFN_libra_error_free error_free;
        // (the preset's parameters, for the Shader settings page: none in a librashader without them)
        PFN_libra_preset_get_runtime_params params_get;
        PFN_libra_preset_free_runtime_params params_free;
        PFN_libra_gl_filter_chain_set_param chain_set_param;
        PFN_libra_gl_filter_chain_get_param chain_get_param;
        vk::Libra vulkan;                         // Its chains for Vulkan; none in a librashader without
        PFN_libra_preset_color_space color_space; // A shader with HDR of its own; none in an older librashader
    };
    const Library *TheLibrary(std::string &error) {
        static Library library;
        static std::string why;
        static const bool opened = [] {
#if defined(_WIN32)
            const char *name = "librashader.dll";
#elif defined(__APPLE__)
            const char *name = "librashader.dylib";
#elif defined(__ANDROID__)
            const char *name = "liblibrashader.so"; // An app's libraries begin with lib
#else
            const char *name = "librashader.so";
#endif
            // (beside the program; in a macOS app, its Frameworks folder; else wherever the system finds it)
            std::vector<std::string> paths;
#ifdef __ANDROID__
            // (on Android, beside the game's own library: the app's folder of them)
            Dl_info self;
            if (dladdr(reinterpret_cast<void *>(&Shading::Available), &self) && self.dli_fname) {
                paths.push_back((std::filesystem::path(self.dli_fname).parent_path() / name).string());
            }
#else
            if (const char *base = SDL_GetBasePath()) {
                paths.push_back(std::string(base) + name);
                paths.push_back(std::string(base) + "../Frameworks/" + name);
            }
#endif
            paths.push_back(name);
            SDL_SharedObject *object = nullptr;
            std::string failed; // (why the first place, beside the game, did not do)
            for (const std::string &path : paths) {
                if ((object = SDL_LoadObject(path.c_str()))) {
                    break;
                }
                if (failed.empty()) {
                    failed = SDL_GetError();
                }
            }
#ifdef __linux__ // For the log
            fprintf(stderr, "shader library: %s\n", object ? "loaded" : failed.c_str());
#endif
            if (!object) {
#ifdef _WIN32
                const char *base = SDL_GetBasePath();
                why = slug::WhyNoShaderLibrary(std::filesystem::u8path(base ? base : "").wstring());
#else
#ifdef __ANDROID__
                why = std::string("this phone can't load the shader library (") + failed + ")";
#else
                why = std::string("no ") + name + " beside the game (" + failed + ")";
#endif
#endif
                return false;
            }
            bool all = true;
            auto take = [&](auto &function, const char *symbol) {
                function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(SDL_LoadFunction(object, symbol));
                all = all && function != nullptr;
            };
            take(library.abi_version, "libra_instance_abi_version");
            take(library.preset_create, "libra_preset_create");
            take(library.preset_free, "libra_preset_free");
            take(library.chain_create, "libra_gl_filter_chain_create");
            take(library.chain_frame, "libra_gl_filter_chain_frame");
            take(library.chain_free, "libra_gl_filter_chain_free");
            take(library.error_write, "libra_error_write");
            take(library.error_free_string, "libra_error_free_string");
            take(library.error_free, "libra_error_free");
            const bool needed = all;
            take(library.color_space, "libra_preset_color_space");
            take(library.vulkan.create, "libra_vk_filter_chain_create");
            take(library.vulkan.frame, "libra_vk_filter_chain_frame");
            take(library.vulkan.free, "libra_vk_filter_chain_free");
            take(library.vulkan.set_param, "libra_vk_filter_chain_set_param");
            take(library.vulkan.get_param, "libra_vk_filter_chain_get_param");
            all = needed;
            take(library.params_get, "libra_preset_get_runtime_params");
            take(library.params_free, "libra_preset_free_runtime_params");
            take(library.chain_set_param, "libra_gl_filter_chain_set_param");
            take(library.chain_get_param, "libra_gl_filter_chain_get_param");
            if (!all) {
                library.params_get = nullptr; // (all four, or none)
            }
            all = needed;
            if (!all || library.abi_version() != LIBRASHADER_CURRENT_ABI) {
                why = std::string(name) + " is not the version the game was made for (or has no OpenGL)";
                SDL_UnloadObject(object);
                return false;
            }
            return true;
        }();
        error = why;
        return opened ? &library : nullptr;
    }
    // A librashader error's message (and the error freed); "" for none
    std::string Message(const Library &library, libra_error_t error) {
        if (!error) {
            return "";
        }
        char *text = nullptr;
        std::string message = library.error_write(error, &text) == 0 && text ? text : "librashader failed";
        if (text) {
            library.error_free_string(&text);
        }
        library.error_free(&error);
        return message;
    }

    // The few OpenGL functions drawn with here (librashader finds its own the same way: SDL_GL_GetProcAddress)
#ifdef _WIN32
#define GL_CALL __stdcall
#else
#define GL_CALL
#endif
    using GLuint = unsigned int;
    using GLenum = unsigned int;
    using GLint = int;
    using GLsizei = int;
    enum : GLenum {
        GL_TEXTURE_2D = 0x0DE1, GL_RGBA = 0x1908, GL_RGBA8 = 0x8058, GL_UNSIGNED_BYTE = 0x1401,
        GL_TEXTURE_MAG_FILTER = 0x2800, GL_TEXTURE_MIN_FILTER = 0x2801, GL_TEXTURE_WRAP_S = 0x2802, GL_TEXTURE_WRAP_T = 0x2803,
        GL_NEAREST = 0x2600, GL_LINEAR = 0x2601, GL_CLAMP_TO_EDGE = 0x812F, GL_TEXTURE_SWIZZLE_A = 0x8E45, GL_ONE = 1,
        GL_TEXTURE_MAX_LEVEL = 0x813D,
        GL_UNPACK_ALIGNMENT = 0x0CF5, GL_UNPACK_ROW_LENGTH = 0x0CF2, GL_SCISSOR_TEST = 0x0C11,
        GL_READ_FRAMEBUFFER = 0x8CA8, GL_DRAW_FRAMEBUFFER = 0x8CA9, GL_COLOR_ATTACHMENT0 = 0x8CE0, GL_COLOR_BUFFER_BIT = 0x4000,
        GL_PACK_ALIGNMENT = 0x0D05,
        GL_VERTEX_SHADER = 0x8B31, GL_FRAGMENT_SHADER = 0x8B30, GL_BLEND = 0x0BE2, GL_ONE_MINUS_SRC_ALPHA = 0x0303, GL_SRC_ALPHA = 0x0302,
        GL_RGB10_A2 = 0x8059, GL_RGBA16F = 0x881A, GL_UNSIGNED_INT_2_10_10_10_REV = 0x8368,
        GL_TRIANGLES = 0x0004, GL_TEXTURE0 = 0x84C0, GL_FRAMEBUFFER = 0x8D40,
    };
    struct Gl {
        void(GL_CALL *GenTextures)(GLsizei, GLuint *);
        void(GL_CALL *DeleteTextures)(GLsizei, const GLuint *);
        void(GL_CALL *BindTexture)(GLenum, GLuint);
        void(GL_CALL *TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
        void(GL_CALL *TexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *);
        void(GL_CALL *TexParameteri)(GLenum, GLenum, GLint);
        void(GL_CALL *PixelStorei)(GLenum, GLint);
        void(GL_CALL *GenFramebuffers)(GLsizei, GLuint *);
        void(GL_CALL *DeleteFramebuffers)(GLsizei, const GLuint *);
        void(GL_CALL *BindFramebuffer)(GLenum, GLuint);
        void(GL_CALL *FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
        void(GL_CALL *BlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, unsigned, GLenum);
        void(GL_CALL *ClearColor)(float, float, float, float);
        void(GL_CALL *Clear)(unsigned);
        void(GL_CALL *Disable)(GLenum);
        void(GL_CALL *ReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);
        // (the overlay's: a texture drawn over the window, blended)
        GLuint(GL_CALL *CreateShader)(GLenum);
        void(GL_CALL *ShaderSource)(GLuint, GLsizei, const char *const *, const GLint *);
        void(GL_CALL *CompileShader)(GLuint);
        void(GL_CALL *DeleteShader)(GLuint);
        GLuint(GL_CALL *CreateProgram)();
        void(GL_CALL *AttachShader)(GLuint, GLuint);
        void(GL_CALL *LinkProgram)(GLuint);
        void(GL_CALL *DeleteProgram)(GLuint);
        void(GL_CALL *UseProgram)(GLuint);
        GLint(GL_CALL *GetUniformLocation)(GLuint, const char *);
        void(GL_CALL *Uniform1i)(GLint, GLint);
        void(GL_CALL *Uniform4f)(GLint, float, float, float, float);
        void(GL_CALL *GenVertexArrays)(GLsizei, GLuint *);
        void(GL_CALL *DeleteVertexArrays)(GLsizei, const GLuint *);
        void(GL_CALL *BindVertexArray)(GLuint);
        void(GL_CALL *DrawArrays)(GLenum, GLint, GLsizei);
        void(GL_CALL *Enable)(GLenum);
        void(GL_CALL *BlendFunc)(GLenum, GLenum);
        void(GL_CALL *ActiveTexture)(GLenum);
        void(GL_CALL *Finish)();
        void(GL_CALL *Viewport)(GLint, GLint, GLsizei, GLsizei);
        bool Load() {
            bool all = true;
            auto take = [&](auto &function, const char *symbol) {
                function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(SDL_GL_GetProcAddress(symbol));
                all = all && function != nullptr;
            };
            take(GenTextures, "glGenTextures");
            take(DeleteTextures, "glDeleteTextures");
            take(BindTexture, "glBindTexture");
            take(TexImage2D, "glTexImage2D");
            take(TexSubImage2D, "glTexSubImage2D");
            take(TexParameteri, "glTexParameteri");
            take(PixelStorei, "glPixelStorei");
            take(GenFramebuffers, "glGenFramebuffers");
            take(DeleteFramebuffers, "glDeleteFramebuffers");
            take(BindFramebuffer, "glBindFramebuffer");
            take(FramebufferTexture2D, "glFramebufferTexture2D");
            take(BlitFramebuffer, "glBlitFramebuffer");
            take(ClearColor, "glClearColor");
            take(Clear, "glClear");
            take(Disable, "glDisable");
            take(ReadPixels, "glReadPixels");
            take(CreateShader, "glCreateShader");
            take(ShaderSource, "glShaderSource");
            take(CompileShader, "glCompileShader");
            take(DeleteShader, "glDeleteShader");
            take(CreateProgram, "glCreateProgram");
            take(AttachShader, "glAttachShader");
            take(LinkProgram, "glLinkProgram");
            take(DeleteProgram, "glDeleteProgram");
            take(UseProgram, "glUseProgram");
            take(GetUniformLocation, "glGetUniformLocation");
            take(Uniform1i, "glUniform1i");
            take(Uniform4f, "glUniform4f");
            take(GenVertexArrays, "glGenVertexArrays");
            take(DeleteVertexArrays, "glDeleteVertexArrays");
            take(BindVertexArray, "glBindVertexArray");
            take(DrawArrays, "glDrawArrays");
            take(Enable, "glEnable");
            take(BlendFunc, "glBlendFunc");
            take(ActiveTexture, "glActiveTexture");
            take(Viewport, "glViewport");
            take(Finish, "glFinish");
            return all;
        }
    } gl;

    // A texture of `width` x `height` with a framebuffer to read it or draw into it
    void MakeTexture(GLuint &texture, GLuint &frame, int width, int height, GLenum filter, GLenum format = GL_RGBA8) {
        if (texture) {
            gl.DeleteTextures(1, &texture);
            gl.DeleteFramebuffers(1, &frame);
        }
        gl.GenTextures(1, &texture);
        gl.BindTexture(GL_TEXTURE_2D, texture);
        gl.TexImage2D(
            GL_TEXTURE_2D, 0, static_cast<GLint>(format), width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        // (one level, complete for a sampler that would blend between levels: librashader's are)
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        // (the picture's fourth byte is spare, not how opaque it is)
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_ONE);
        gl.BindTexture(GL_TEXTURE_2D, 0);
        gl.GenFramebuffers(1, &frame);
        gl.BindFramebuffer(GL_READ_FRAMEBUFFER, frame);
        gl.FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        gl.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    }
} // namespace

namespace {
    libra_gl_filter_chain_t *Chain(void *&chain) {
        return reinterpret_cast<libra_gl_filter_chain_t *>(&chain);
    }
} // namespace

bool Shading::Available(std::string &error) {
    return TheLibrary(error) != nullptr;
}

Shading::~Shading() {
    Close();
}

void Shading::Run() {
    std::unique_lock<std::mutex> hold(m_mutex);
    for (;;) {
        m_changed.wait(hold, [this] { return m_job || m_stop; });
        if (!m_job) {
            return;
        }
        hold.unlock();
        m_job();
        hold.lock();
        m_job = nullptr;
        m_changed.notify_all();
    }
}

void Shading::Wait() {
    if (m_thread.joinable()) {
        std::unique_lock<std::mutex> hold(m_mutex);
        m_changed.wait(hold, [this] { return !m_job; });
    }
}

void Shading::Give(std::function<void()> job) {
    if (!m_threaded) {
        job();
        return;
    }
    std::unique_lock<std::mutex> hold(m_mutex);
    if (!m_thread.joinable()) {
        m_thread = std::thread([this] { Run(); });
    }
    m_changed.wait(hold, [this] { return !m_job; });
    m_job = std::move(job);
    m_changed.notify_all();
}

void Shading::Do(const std::function<void()> &job) {
    Give(job);
    Wait();
}

void Shading::Current() {
    if (m_context) {
        SDL_GL_MakeCurrent(m_glWindow, m_context);
    }
}

bool Shading::Open(SDL_Window *window, std::string &error, const slughdr::Look *hdr, bool vulkan) {
    if (!hdr && !Available(error)) {
        return false;
    }
    m_window = m_glWindow = window;
    if (vulkan && !hdr) {
        if (!TheLibrary(error)->vulkan.There()) {
            error = "this librashader has no Vulkan";
            return false;
        }
        auto drawer = std::make_shared<vk::Drawer>();
        if (!drawer->Open(Native(window), error)) {
            return false;
        }
        m_vk = std::move(drawer);
        m_vsync = false;
        return true;
    }
#ifdef __ANDROID__ // The app has one window, so OpenGL can't have another: Vulkan or nothing
    if (hdr) {
        std::string none;
        const Library *library = TheLibrary(none);
        if (!vulkan || (library && !library->vulkan.There())) {
            error = "Vulkan can't draw your shaders here";
            return false;
        }
        OpenLight(window, *hdr, error);
        return m_vk != nullptr;
    }
#endif
    if (hdr && vulkan) {
        std::string none;
        const Library *library = TheLibrary(none);
        if (!library || library->vulkan.There()) { // Without any librashader there is still HDR
            const bool offered = OpenLight(window, *hdr, error);
            if (m_vk) {
                return true;
            }
            if (!offered) {
                return false;
            }
            fprintf(stderr, "shader: no Vulkan in HDR: %s; OpenGL draws it\n", error.c_str());
        }
    }
    if (hdr && !OpenHdr(window, *hdr, error)) {
        return false;
    }
#ifdef __linux__
    if (hdr) {
        fprintf(stderr, "HDR: in use, shaders by OpenGL\n");
    }
#endif
#ifdef __ANDROID__
    // (OpenGL ES 3, which librashader draws with too: 3.2 where there is one, else 3.0; as cps2recomp's)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
    m_context = SDL_GL_CreateContext(window);
    if (!m_context) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
        m_context = SDL_GL_CreateContext(window);
    }
#else
    // (OpenGL 3.3's core, the least librashader takes: on macOS that gives its newest, 4.1)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    m_context = SDL_GL_CreateContext(m_glWindow);
#endif
    if (!m_context) {
        error = SDL_GetError();
        CloseHdr();
        return false;
    }
    const bool loaded = gl.Load();
    fprintf(stderr, "shader: drawn by OpenGL\n");
    SDL_GL_SetSwapInterval(0); // (a frame is shown when it is done, not held for the display: docs/LAG.md)
    m_vsync = false;
#if defined(__linux__) && !defined(__ANDROID__)
    const char *threaded = getenv("NEOGECOMP_SHADE_THREAD");
    m_threaded = threaded && atoi(threaded) != 0; // off unless asked for: as on Windows, where all this has been tried
    if (m_threaded) {
        SDL_GL_MakeCurrent(m_glWindow, nullptr); // The thread's from here: a context is current on one thread at a time
    }
#endif
    if (!loaded) {
        error = "the window's OpenGL is too old for shaders (3.3, or OpenGL ES 3, is needed)";
        Close();
        return false;
    }
    return true;
}

// False: the screen doesn't take HDR
bool Shading::OpenLight(SDL_Window *window, const slughdr::Look &look, std::string &error) {
    m_look = look;
    // gamescope: OpenHdr's half a second
    for (int tries = slughdr::Offered(Native(window)) == slughdr::Offer::Unknown ? 10 : 1;; tries--) {
        auto drawer = std::make_shared<vk::Drawer>();
        if (drawer->Open(Native(window), error, true)) {
            m_vk = std::move(drawer);
            m_light = true;
            m_vsync = false;
#ifdef __ANDROID__
            slug_app_tell(SLUG_APP_HDR, 1);
#endif
            return true;
        }
        if (drawer->offered || tries <= 1) {
            return drawer->offered;
        }
        drawer.reset();
        SDL_PumpEvents();
        SDL_Delay(50);
    }
}

void Shading::SetVsync(bool on) {
    if (m_hdr) {
        Do([&] { m_hdr->vsync = on; });
        return;
    }
    if (!Ready() || on == m_vsync) {
        return;
    }
    m_vsync = on;
    if (m_vk) {
        m_vk->vsync = on;
        return;
    }
    Do([&] {
        SDL_GL_MakeCurrent(m_glWindow, m_context);
        SDL_GL_SetSwapInterval(on ? 1 : 0);
    });
}

void Shading::Close() {
    if (m_vk) {
        Wait();
        for (Link &link : m_links) {
            Free(link);
        }
        m_links.clear();
        m_vk.reset(); // And its pictures
#ifdef __ANDROID__
        if (m_light) {
            slug_app_tell(SLUG_APP_HDR, 0);
        }
#endif
        m_light = false;
        m_menu = 0;
        m_menuWidth = m_menuHeight = 0;
        m_under.clear();
    }
    if (m_context) {
        Do([&] {
            SDL_GL_MakeCurrent(m_glWindow, m_context);
            std::string error;
            for (Link &link : m_links) {
                Free(link);
            }
            m_links.clear();
            if (m_program) {
                gl.DeleteProgram(m_program);
                gl.DeleteVertexArrays(1, &m_array);
            }
            if (m_hdrProgram) {
                gl.DeleteProgram(m_hdrProgram);
            }
            if (m_canvasFrame) {
                gl.DeleteFramebuffers(1, &m_canvasFrame);
            }
            for (GLuint *texture : {&m_picture, &m_overlay, &m_layer, &m_canvas, &m_menu}) {
                if (*texture) {
                    gl.DeleteTextures(1, texture);
                }
            }
            for (int i = 0; i < 4; i++) {
                if (m_bd[i]) {
                    gl.DeleteTextures(1, &m_bd[i]);
                    gl.DeleteFramebuffers(1, &m_bdFrame[i]);
                }
            }
            if (m_bdProgram) {
                gl.DeleteProgram(m_bdProgram);
            }
            if (m_pictureFrame) {
                gl.DeleteFramebuffers(1, &m_pictureFrame);
            }
            if (m_threaded) {
                SDL_GL_MakeCurrent(m_glWindow, nullptr);
            }
        });
        if (m_thread.joinable()) {
            {
                std::lock_guard<std::mutex> hold(m_mutex);
                m_stop = true;
            }
            m_changed.notify_all();
            m_thread.join();
            m_stop = false;
        }
        SDL_GL_DestroyContext(m_context);
    }
    CloseHdr();
    m_threaded = false;
    m_context = nullptr;
    m_picture = m_pictureFrame = 0;
    for (int i = 0; i < 4; i++) {
        m_bd[i] = m_bdFrame[i] = 0;
        m_bdW[i] = m_bdH[i] = 0;
    }
    m_bdProgram = 0;
    m_overlay = m_layer = m_program = m_array = 0;
    m_overlayWidth = m_overlayHeight = m_layerWidth = m_layerHeight = 0;
    m_width = m_height = 0;
}

namespace {
// How many times larger than its picture a preset draws when it isn't the last: what its passes come to when the last
// of them says so (ScaleFX: 3), else twice (one made for the window's own size: a CRT, xBRZ)
int NaturalSize(std::string file) {
    namespace fs = std::filesystem;
    for (int deep = 0; deep < 8; deep++) {
        std::ifstream in(recomp::shaders::PathOf(file), std::ios::binary);
        std::map<std::string, std::string> values;
        std::string reference;
        for (std::string line; std::getline(in, line);) {
            const auto bare = [](std::string s) {
                const auto dull = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '"'; };
                while (!s.empty() && dull(s.back())) s.pop_back();
                while (!s.empty() && dull(s.front())) s.erase(s.begin());
                return s;
            };
            if (const size_t at = line.find("#reference"); at != std::string::npos) {
                reference = reference.empty() ? bare(line.substr(at + 10)) : reference;
            } else if (const size_t equals = line.find('='); equals != std::string::npos) {
                values[bare(line.substr(0, equals))] = bare(line.substr(equals + 1));
            }
        }
        if (!values.count("shaders") && !reference.empty()) {
            file =
                recomp::shaders::Utf8(recomp::shaders::PathOf(file).parent_path() / recomp::shaders::PathOf(reference));
            continue;
        }
        const int passes = std::atoi(values["shaders"].c_str());
        double size = 1;
        for (int i = 0; i < passes; i++) {
            const std::string n = std::to_string(i);
            const auto of = [&](const char *a, const char *b) {
                return values.count(a + n) ? values[a + n] : values[b + n];
            };
            const std::string type = of("scale_type_y", "scale_type"), scale = of("scale_y", "scale");
            if (type.empty() || type == "source") {
                size *= scale.empty() ? 1 : std::atof(scale.c_str());
            } else {
                size = 0; // The window's, or a size of its own
            }
            if (i == passes - 1 && type.empty() && scale.empty()) {
                size = 0; // RetroArch: the last pass draws at the window's size unless it says another
            }
        }
        return size >= 1.5 ? std::clamp(static_cast<int>(std::lround(size)), 2, 8) : 2;
    }
    return 2;
}
} // namespace

// The most across or down one before the last draws at: every pass inside it may be as large, 8 or 16 bytes a pixel
constexpr uint32_t kMostPixels = 4096;

// librashader 0.12.0 leaves some of a chain's OpenGL objects behind when it is freed, until the window closes (about 1
// MB for the small presets, as much as its pictures for one with a large frame). It gets its OpenGL functions from us,
// so what each chain makes is noted here, and what is left of it goes with it. (All on the one thread that draws.)
namespace {
enum Made { kTextures, kFrames, kBuffers, kSamplers, kArrays, kPrograms, kShaders, kMadeKinds };

using MadeList = std::vector<std::pair<int, uint32_t>>;
MadeList *making = nullptr; // The chain's whose turn it is

struct Making {
    explicit Making(MadeList &list) { making = &list; }

    ~Making() { making = nullptr; }
};

void *theirs[4][kMadeKinds]; // The driver's own: Gen, Create, Create of a kind, Delete

void Note(int kind, GLsizei n, const GLuint *names) {
    for (GLsizei i = 0; making && names && i < n; i++) {
        if (names[i]) {
            making->push_back({kind, names[i]});
        }
    }
}

void Gone(int kind, GLsizei n, const GLuint *names) {
    for (GLsizei i = 0; making && names && i < n; i++) {
        making->erase(
            std::remove(making->begin(), making->end(), std::pair<int, uint32_t>(kind, names[i])), making->end());
    }
}

template <int Way, int Kind> void GL_CALL Gen(GLsizei n, GLuint *names) {
    reinterpret_cast<void(GL_CALL *)(GLsizei, GLuint *)>(theirs[Way][Kind])(n, names);
    Note(Kind, n, names);
}

void GL_CALL CreateTextures(GLenum target, GLsizei n, GLuint *names) {
    reinterpret_cast<void(GL_CALL *)(GLenum, GLsizei, GLuint *)>(theirs[2][kTextures])(target, n, names);
    Note(kTextures, n, names);
}

template <int Kind> void GL_CALL Delete(GLsizei n, const GLuint *names) {
    Gone(Kind, n, names);
    reinterpret_cast<void(GL_CALL *)(GLsizei, const GLuint *)>(theirs[3][Kind])(n, names);
}

GLuint GL_CALL CreateProgram() {
    const GLuint name = reinterpret_cast<GLuint(GL_CALL *)()>(theirs[2][kPrograms])();
    Note(kPrograms, 1, &name);
    return name;
}

GLuint GL_CALL CreateShader(GLenum type) {
    const GLuint name = reinterpret_cast<GLuint(GL_CALL *)(GLenum)>(theirs[2][kShaders])(type);
    Note(kShaders, 1, &name);
    return name;
}

template <int Kind> void GL_CALL DeleteOne(GLuint name) {
    Gone(Kind, 1, &name);
    reinterpret_cast<void(GL_CALL *)(GLuint)>(theirs[3][Kind])(name);
}

#ifdef __ANDROID__
// librashader has no black round the picture (clamp to border) in OpenGL ES, because 3.0 and 3.1 may not: a curved
// monitor's corners were filled with its outermost pixels. Most phones can. The first four samplers it makes are for it.
void(GL_CALL *setSampler)(GLuint, GLenum, GLint);
bool borders;

void GL_CALL SetSampler(GLuint name, GLenum what, GLint value) {
    constexpr GLenum kWrapS = 0x2802, kWrapT = 0x2803;
    constexpr GLint kToEdge = 0x812F, kToBorder = 0x812D;
    if (borders && making && (what == kWrapS || what == kWrapT) && value == kToEdge &&
        std::count_if(making->begin(), making->end(), [](const auto &one) { return one.first == kSamplers; }) <= 4) {
        value = kToBorder;
    }
    setSampler(name, what, value);
}
#endif

const void *Noted(const char *name) {
    struct Ours {
        const char *name;
        int way, kind;
        const void *function;
    };

    const auto of = [](auto function) { return reinterpret_cast<const void *>(function); };
    static const Ours ours[] = {
        {"glGenTextures", 0, kTextures, of(&Gen<0, kTextures>)},
        {"glDeleteTextures", 3, kTextures, of(&Delete<kTextures>)},
        {"glGenFramebuffers", 0, kFrames, of(&Gen<0, kFrames>)},
        {"glDeleteFramebuffers", 3, kFrames, of(&Delete<kFrames>)},
        {"glGenBuffers", 0, kBuffers, of(&Gen<0, kBuffers>)},
        {"glDeleteBuffers", 3, kBuffers, of(&Delete<kBuffers>)},
        {"glGenSamplers", 0, kSamplers, of(&Gen<0, kSamplers>)},
        {"glDeleteSamplers", 3, kSamplers, of(&Delete<kSamplers>)},
        {"glGenVertexArrays", 0, kArrays, of(&Gen<0, kArrays>)},
        {"glDeleteVertexArrays", 3, kArrays, of(&Delete<kArrays>)},
        {"glCreateTextures", 2, kTextures, of(&CreateTextures)},
        {"glCreateFramebuffers", 1, kFrames, of(&Gen<1, kFrames>)},
        {"glCreateBuffers", 1, kBuffers, of(&Gen<1, kBuffers>)},
        {"glCreateSamplers", 1, kSamplers, of(&Gen<1, kSamplers>)},
        {"glCreateVertexArrays", 1, kArrays, of(&Gen<1, kArrays>)},
        {"glCreateProgram", 2, kPrograms, of(&CreateProgram)},
        {"glDeleteProgram", 3, kPrograms, of(&DeleteOne<kPrograms>)},
        {"glCreateShader", 2, kShaders, of(&CreateShader)},
        {"glDeleteShader", 3, kShaders, of(&DeleteOne<kShaders>)},
    };
    void *found = reinterpret_cast<void *>(SDL_GL_GetProcAddress(name));
#ifdef __ANDROID__
    if (found && !strcmp(name, "glSamplerParameteri")) {
        setSampler = reinterpret_cast<decltype(setSampler)>(found);
        borders = SDL_GL_ExtensionSupported("GL_EXT_texture_border_clamp") ||
            SDL_GL_ExtensionSupported("GL_OES_texture_border_clamp") ||
            SDL_GL_ExtensionSupported("GL_NV_texture_border_clamp");
        return reinterpret_cast<const void *>(&SetSampler);
    }
#endif
    for (const Ours &one : ours) {
        if (found && !strcmp(one.name, name)) {
            theirs[one.way][one.kind] = found;
            return one.function;
        }
    }
    return found;
}

// What is left of a chain that has been freed, or was never finished
void Sweep(MadeList &list) {
    for (const auto &[kind, name] : list) {
        void *function = theirs[3][kind];
        if (!function) {
            continue;
        }
        if (kind == kPrograms || kind == kShaders) {
            reinterpret_cast<void(GL_CALL *)(GLuint)>(function)(name);
        } else {
            reinterpret_cast<void(GL_CALL *)(GLsizei, const GLuint *)>(function)(1, &name);
        }
    }
    list.clear();
}
} // namespace

bool Shading::Loaded() const {
    return std::any_of(m_links.begin(), m_links.end(), [](const Link &link) { return link.chain != nullptr; });
}

void Shading::Free(Link &link) {
    std::string error;
    if (m_vk) {
        if (link.chain) {
            m_vk->Idle();
            Message(*TheLibrary(error), TheLibrary(error)->vulkan.free(&link.chain));
            link.chain = nullptr;
        }
        m_vk->Drop(link.drawn);
        m_vk->Drop(link.deep);
        return;
    }
    if (link.chain) {
        const Making now(link.made);
        TheLibrary(error)->chain_free(Chain(link.chain));
        link.chain = nullptr;
    }
    Sweep(link.made);
    if (link.drawn) {
        gl.DeleteTextures(1, &link.drawn);
        gl.DeleteFramebuffers(1, &link.drawnFrame);
        link.drawn = link.drawnFrame = 0;
    }
    if (link.deep) {
        gl.DeleteTextures(1, &link.deep);
        gl.DeleteFramebuffers(1, &link.deepFrame);
        link.deep = link.deepFrame = 0;
    }
}

void Shading::LoadList(std::vector<Link> links, bool again) {
    if (!Ready()) {
        return;
    }
    Do([&] {
        Current();
        // What stays is taken over first and the rest freed, and only then the new ones made: never both at once
        for (Link &link : links) {
            const auto had = std::find_if(m_links.begin(), m_links.end(),
                [&](const Link &l) { return l.key == link.key && l.preset == link.preset; });
            if (!again && had != m_links.end() && (had->chain || !had->problem.empty())) {
                const int size = link.size;
                link = std::move(*had);
                link.size = size;
                had->chain = nullptr;
                had->drawn = had->drawnFrame = had->deep = had->deepFrame = 0;
                had->preset.clear(); // taken
            }
        }
        for (Link &link : m_links) {
            Free(link);
        }
        m_links.clear();
        for (Link &link : links) {
            if (link.chain || !link.problem.empty()) {
                continue; // As it was
            }
            link.natural = NaturalSize(link.preset);
            if (!LoadNow(link, link.problem) && link.problem.empty()) {
                link.problem = "librashader failed";
            }
        }
        m_links = std::move(links);
    });
}

void Shading::Upload(const uint32_t *pixels, int width, int height) {
    if (m_vk) {
        if (!m_picture || width != m_width || height != m_height) {
            m_vk->Make(m_picture, width, height, true);
            m_width = width;
            m_height = height;
        }
        m_vk->Write(m_picture, pixels, true);
        return;
    }
    if (!m_picture || width != m_width || height != m_height) {
        MakeTexture(m_picture, m_pictureFrame, width, height, GL_LINEAR);
        m_width = width;
        m_height = height;
    }
    gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    gl.PixelStorei(GL_UNPACK_ROW_LENGTH, width);
    gl.BindTexture(GL_TEXTURE_2D, m_picture);
    gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    gl.BindTexture(GL_TEXTURE_2D, 0);
}

uint32_t Shading::Draw(int width, int height, bool timed, bool deep) {
    m_drawnKind = slughdr::kSdr;
    std::string error;
    const Library *library = TheLibrary(error);
    libra_image_gl_t in = {m_picture, GL_RGBA8, static_cast<uint32_t>(m_width), static_cast<uint32_t>(m_height)};
    size_t last = m_links.size();
    for (size_t i = 0; i < m_links.size(); i++) {
        last = m_links[i].chain ? i : last;
    }
    for (size_t i = 0; i < m_links.size(); i++) {
        Link &link = m_links[i];
        if (!link.chain) {
            continue;
        }
        // The last one draws at the size shown; one before it at a whole multiple of what it is given, so that the
        // lines or pixels of the next one still fall on the picture's own
        int w = width, h = height;
        if (i != last && link.size >= 0) {
            int times = link.size ? link.size : link.natural;
            while (times > 1 &&
                (in.width * times > kMostPixels || in.height * times > kMostPixels ||
                    (!link.size && in.height * times > static_cast<uint32_t>(std::max(height, m_height * 2))))) {
                times--;
            }
            w = static_cast<int>(in.width) * times;
            h = static_cast<int>(in.height) * times;
        }
        // HDR: the last one's picture of 10 bits a colour, or as it says itself when it makes HDR of its own
        const bool deepNow = deep && i == last;
        const GLenum format = !deepNow ? GL_RGBA8 : link.kind == slughdr::kScRgb ? GL_RGBA16F : GL_RGB10_A2;
        if (deepNow) {
            if (!link.deep || w != link.deepWidth || h != link.deepHeight) {
                if (m_vk) {
                    m_vk->Make(link.deep, w, h, false,
                        format == GL_RGBA16F ? VK_FORMAT_R16G16B16A16_SFLOAT : vk::kLightFormat);
                } else {
                    MakeTexture(link.deep, link.deepFrame, w, h, GL_NEAREST, format);
                }
                link.deepWidth = w;
                link.deepHeight = h;
            }
        } else if (!link.drawn || w != link.width || h != link.height) {
            if (m_vk) {
                m_vk->Make(link.drawn, w, h, i != last);
            } else {
                MakeTexture(link.drawn, link.drawnFrame, w, h, i == last ? GL_NEAREST : GL_LINEAR);
            }
            link.width = w;
            link.height = h;
        }
        const libra_image_gl_t out = {
            deepNow ? link.deep : link.drawn, format, static_cast<uint32_t>(w), static_cast<uint32_t>(h)};
        const libra_viewport_t viewport = {0, 0, static_cast<uint32_t>(w), static_cast<uint32_t>(h)};
        frame_gl_opt_t options = {};
        options.version = LIBRASHADER_CURRENT_VERSION;
        options.frame_direction = 1;
        options.total_subframes = options.current_subframe = 1;
        options.frames_per_second = framesPerSecond;
        options.frametime_delta = static_cast<uint32_t>(std::lround(1000.0f / framesPerSecond));
        options.brightness_nits = 200;
        if (deepNow) {
            options.color_space = link.kind == slughdr::kHdr10 ? LIBRA_COLOR_SPACE_HDR10
                : link.kind == slughdr::kScRgb                 ? LIBRA_COLOR_SPACE_SC_RGB
                                                               : LIBRA_COLOR_SPACE_SDR;
            options.brightness_nits = m_look.paper;
            options.expand_gamut = m_look.wide;
        }
        const auto finish = [&] { m_vk ? m_vk->Finish() : gl.Finish(); };
        if (timed) {
            finish();
        }
        const auto from = std::chrono::steady_clock::now();
        std::string failed;
        if (m_vk) {
            vk::LibraFrame same{};
            same.version = options.version;
            same.frame_direction = options.frame_direction;
            same.total_subframes = options.total_subframes;
            same.current_subframe = options.current_subframe;
            same.frames_per_second = options.frames_per_second;
            same.frametime_delta = options.frametime_delta;
            same.brightness_nits = options.brightness_nits;
            same.color_space = options.color_space;
            same.expand_gamut = options.expand_gamut;
            failed = Message(*library,
                m_vk->Frame(library->vulkan, &link.chain, link.frame++, in.handle, out.handle, viewport, same));
            if (!failed.empty()) { // What is half written of this picture is never given to the card: the window is
                                   // made again, for OpenGL
                fprintf(stderr, "shader %s: %s\n", link.preset.c_str(), failed.c_str());
                m_vk->lost = true;
                break;
            }
        } else {
            making = &link.made; // It makes its pictures again when the size changes
            failed = Message(
                *library, library->chain_frame(Chain(link.chain), link.frame++, in, out, &viewport, nullptr, &options));
            making = nullptr;
        }
        if (timed) {
            finish();
            const double took =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
            // The first pictures after a load are slower
            link.milliseconds = link.frame > 4 && link.milliseconds > 0 ? std::min(link.milliseconds, took) : took;
        }
        // librashader leaves its own framebuffers and scissor as they were in its last pass
        if (!m_vk) {
            gl.Disable(GL_SCISSOR_TEST);
        }
        if (failed.empty()) {
            in = out;
            m_drawnKind = deepNow ? link.kind : static_cast<int>(slughdr::kSdr);
        } else {
            fprintf(stderr, "shader %s: %s\n", link.preset.c_str(), failed.c_str());
            link.problem = failed;
            Free(link); // The picture goes on without it
        }
    }
    m_drawnWidth = static_cast<int>(in.width);
    m_drawnHeight = static_cast<int>(in.height);
    return in.handle;
}

bool Shading::Through(
    const uint32_t *pixels, int width, int height, int outWidth, int outHeight, std::vector<uint32_t> &out) {
    Wait();
    if (!Ready() || !Loaded() || outWidth < 1 || outHeight < 1) {
        return false;
    }
    bool drawn = false;
    Do([&] {
        Current();
        Upload(pixels, width, height);
        if (m_vk && !m_vk->Begin()) {
            return;
        }
        const GLuint result = Draw(outWidth, outHeight, true);
        const auto link =
            std::find_if(m_links.begin(), m_links.end(), [&](const Link &l) { return l.drawn == result; });
        if (m_vk) { // sent off in any case
            std::vector<uint32_t> all;
            if (m_vk->Done(result, all) && link != m_links.end() && link->width == outWidth &&
                link->height == outHeight) {
                out = std::move(all);
                drawn = true;
            }
            return;
        }
        if (link == m_links.end() || link->width != outWidth || link->height != outHeight) {
            return;
        }
        out.resize(static_cast<size_t>(outWidth) * outHeight);
        gl.BindFramebuffer(GL_READ_FRAMEBUFFER, link->drawnFrame);
        gl.PixelStorei(GL_PACK_ALIGNMENT, 4);
        gl.ReadPixels(0, 0, outWidth, outHeight, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
        gl.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        for (uint32_t &p : out) {
            p |= 0xFF000000u;
        }
        drawn = true;
    });
    return drawn;
}

bool Shading::LoadNow(Link &link, std::string &error) {
    const Library *library = TheLibrary(error);
    if (!library || !Ready()) {
        return false;
    }
    Current();
    libra_shader_preset_t made = nullptr;
    if ((error = Message(*library, library->preset_create(link.preset.c_str(), &made))) != "") {
        return false;
    }
    if (Hdr() && library->color_space) {
        LIBRA_COLOR_SPACE space = LIBRA_COLOR_SPACE_SDR;
        if (Message(*library, library->color_space(&made, &space)).empty()) {
            link.kind = space == LIBRA_COLOR_SPACE_HDR10 ? slughdr::kHdr10
                : space == LIBRA_COLOR_SPACE_SDR         ? slughdr::kSdr
                                                         : slughdr::kScRgb;
        }
    }
    // (its parameters, before the chain uses the preset up: each once, the first pass's)
    std::vector<recomp::shaders::Parameter> parameters;
    if (library->params_get) {
        libra_preset_param_list_t list = {};
        if (Message(*library, library->params_get(&made, &list)).empty()) {
            for (uint64_t i = 0; i < list.length; i++) {
                const libra_preset_param_t &p = list.parameters[i];
                if (!p.name || std::any_of(parameters.begin(), parameters.end(), [&](const recomp::shaders::Parameter &had) { return had.name == p.name; })) {
                    continue;
                }
                parameters.push_back({p.name, p.description ? p.description : "", p.initial, p.minimum, p.maximum, p.step});
            }
            library->params_free(list);
        }
    }
    const auto initial =
        [&](const auto &get) { // Each one's own value as the preset sets it, where the preset sets one: the chain's
            for (recomp::shaders::Parameter &p : parameters) {
                float value = p.initial;
                if (Message(*library, get(p.name.c_str(), &value)).empty()) {
                    p.initial = value;
                }
            }
            link.parameters = std::move(parameters);
        };
    if (m_vk) {
        vk::LibraOptions how{};
        how.version = LIBRASHADER_CURRENT_VERSION;
        how.frames_in_flight = 1; // Each picture is waited for before the next: slug_shade_vk.h
        how.disable_cache = true;
        vk::LibraChain chain = nullptr;
        m_vk->Idle();
        if ((error = Message(*library, library->vulkan.create(&made, m_vk->Device(), &how, &chain))) != "") {
            return false;
        }
        link.chain = chain;
        link.frame = 0;
        initial([&](const char *name, float *value) { return library->vulkan.get_param(&link.chain, name, value); });
        return true;
    }
    filter_chain_gl_opt_t options = {};
    options.version = LIBRASHADER_CURRENT_VERSION;
#ifdef __ANDROID__
    options.glsl_version = 0; // (the context's own: OpenGL ES 3's)
#else
    options.glsl_version = 410;
#endif
    options.disable_cache = true; // (the cache needs OpenGL 4.5, which macOS has not)
    libra_gl_filter_chain_t chain = nullptr;
    auto loader = [](const char *name) { return Noted(name); };
    // (the preset is used up by this, made into the chain or not)
    const Making now(link.made);
    if ((error = Message(*library, library->chain_create(&made, loader, &options, &chain))) != "") {
        Sweep(link.made);
        return false;
    }
    link.chain = chain;
    link.frame = 0;
    initial([&](const char *name, float *value) { return library->chain_get_param(Chain(link.chain), name, value); });
    return true;
}

void Shading::SetParameter(size_t at, const std::string &name, float value) {
    Do([&] {
        std::string error;
        const Library *library = TheLibrary(error);
        if (library && library->chain_set_param && at < m_links.size() && m_links[at].chain) {
            const std::string failed = Message(*library,
                m_vk ? library->vulkan.set_param(&m_links[at].chain, name.c_str(), value)
                     : library->chain_set_param(Chain(m_links[at].chain), name.c_str(), value));
            if (!failed.empty()) {
                fprintf(stderr, "shader: %s = %g: %s\n", name.c_str(), static_cast<double>(value), failed.c_str());
            }
        }
    });
}

void Shading::Show(const uint32_t *pixels, int width, int height, const SDL_FRect &where, bool shade, int turn, bool overlay) {
    Wait();
    SDL_GetWindowSizeInPixels(m_window, &m_windowWidth, &m_windowHeight);
    Do([&] { ShowNow(pixels, width, height, where, shade, turn, overlay); });
}

void Shading::ShowLater(std::function<const uint32_t *(int &, int &)> picture, const SDL_FRect &where, int turn) {
    Wait();
    SDL_GetWindowSizeInPixels(m_window, &m_windowWidth, &m_windowHeight);
    Give([this, picture = std::move(picture), where, turn] {
        int width = 0, height = 0;
        if (const uint32_t *pixels = picture(width, height)) {
            ShowNow(pixels, width, height, where, true, turn, true);
        }
    });
}

// ShowNow's order by Vulkan, into a picture of the window's size that then goes to the window (here the rows count from
// the top)
void Shading::ShowVulkan(
    const uint32_t *pixels, int width, int height, const SDL_FRect &where, bool shade, int turn, bool overlay) {
    turn &= 3;
    if (m_windowWidth < 1 || m_windowHeight < 1) {
        return; // minimised
    }
    Upload(pixels, width, height);
    if (!m_vk->Begin(m_windowWidth, m_windowHeight)) {
        return;
    }
    if (m_backdrop && where.w >= 1 && where.h >= 1) {
        Backdrop(where, turn, m_windowWidth, m_windowHeight);
    }
    const int left = static_cast<int>(std::lround(where.x)), right = static_cast<int>(std::lround(where.x + where.w));
    const int top = static_cast<int>(std::lround(where.y)), foot = static_cast<int>(std::lround(where.y + where.h));
    const int w = right - left, h = foot - top;
    if (w > 0 && h > 0) {
        const uint32_t drawn = shade && Loaded() ? Draw(turn & 1 ? h : w, turn & 1 ? w : h, false) : m_picture;
        m_vk->Lay(drawn, 0, left, top, w, h, {{}, {1, 1, 0, 0}, turn, 1}, false);
        if (overlay) {
            m_vk->Lay(m_overlay, 0, left, top, w, h, {{}, {1, 1, 0, 0}, 0, 1}, true);
        }
        m_vk->Lay(m_layer, 0, 0, 0, m_windowWidth, m_windowHeight, {{}, {1, 1, 0, 0}, 0, 1}, true);
    }
    m_vk->Show(keepLast ? &m_last : nullptr);
    if (keepLast) {
        m_lastWidth = m_windowWidth;
        m_lastHeight = m_windowHeight;
    }
}

void Shading::ShowNow(const uint32_t *pixels, int width, int height, const SDL_FRect &where, bool shade, int turn, bool overlay) {
    if (m_vk && !m_light) {
        ShowVulkan(pixels, width, height, where, shade, turn, overlay);
        return;
    }
    if (Hdr()) {
        ShowHdr(pixels, width, height, where, shade, overlay);
        return;
    }
    std::string error;
    const Library *library = TheLibrary(error);
    if (!m_context || !library) {
        return;
    }
    SDL_GL_MakeCurrent(m_glWindow, m_context);
    turn &= 3;
    Upload(pixels, width, height);

    const int windowWidth = m_windowWidth, windowHeight = m_windowHeight;
    gl.Disable(GL_SCISSOR_TEST);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    gl.Viewport(0, 0, windowWidth, windowHeight);
    gl.ClearColor(0, 0, 0, 1);
    gl.Clear(GL_COLOR_BUFFER_BIT);
    if (m_backdrop && where.w >= 1 && where.h >= 1) {
        Backdrop(where, turn, windowWidth, windowHeight);
        gl.Viewport(0, 0, windowWidth, windowHeight);
    }
    // (the window's rows count up from its foot, and the picture's first row is its top)
    const int left = static_cast<int>(std::lround(where.x)), right = static_cast<int>(std::lround(where.x + where.w));
    const int top = windowHeight - static_cast<int>(std::lround(where.y)), foot = windowHeight - static_cast<int>(std::lround(where.y + where.h));
    if (shade && Loaded()) {
        // The presets draw the picture, the last into a texture of `where`'s size (before it is turned: across and down
        // swapped for a quarter turn), which then goes to the window
        const int drawnWidth = turn & 1 ? top - foot : right - left, drawnHeight = turn & 1 ? right - left : top - foot;
        if (drawnWidth <= 0 || drawnHeight <= 0) {
            SDL_GL_SwapWindow(m_window);
            return;
        }
        const GLuint drawn = Draw(drawnWidth, drawnHeight, false);
        gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        // drawn, never blitted: a window the driver gives samples of its own (an antialiasing override in the
        // NVIDIA control panel) takes no glBlitFramebuffer of another size, GL_INVALID_OPERATION, and stayed black;
        // where no preset could draw, the picture itself, never a black window
        Lay(drawn, left, foot, right - left, top - foot, turn, false);
    } else {
        // (the menu, larger than the window's picture: drawn, as above, whatever the window's samples)
        Lay(m_picture, left, foot, right - left, top - foot, turn, false);
    }
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    if (overlay && m_overlay) {
        Lay(m_overlay, left, foot, right - left, top - foot, 0, true);
    }
    if (m_layer) {
        Lay(m_layer, 0, 0, windowWidth, windowHeight, 0, true);
    }
    if (keepLast) {
        Keep();
    }
    SDL_GL_SwapWindow(m_window);
}

void Shading::SetOverlay(const uint32_t *pixels, int width, int height) {
    // (sharp, as the GPU's window draws it: gpu_base.h)
    Texture(m_overlay, m_overlayWidth, m_overlayHeight, pixels, width, height, GL_NEAREST);
}

void Shading::SetWindowLayer(const uint32_t *pixels, int width, int height, bool sharp) {
    Texture(m_layer, m_layerWidth, m_layerHeight, pixels, width, height, sharp ? GL_NEAREST : GL_LINEAR);
}

void Shading::Texture(uint32_t &texture, int &haveWidth, int &haveHeight, const uint32_t *pixels, int width, int height, int filter) {
    if (Ready()) {
        Do([&] { TextureNow(texture, haveWidth, haveHeight, pixels, width, height, filter); });
    }
}

void Shading::TextureNow(uint32_t &texture, int &haveWidth, int &haveHeight, const uint32_t *pixels, int width, int height, int filter) {
    if (m_vk) {
        if (!pixels) {
            m_vk->Drop(texture);
            haveWidth = haveHeight = 0;
            return;
        }
        if (!texture || width != haveWidth || height != haveHeight) {
            m_vk->Make(texture, width, height, filter != GL_NEAREST);
            haveWidth = width;
            haveHeight = height;
        }
        m_vk->Smooth(texture, filter != GL_NEAREST);
        m_vk->Write(texture, pixels, false);
        return;
    }
    Current();
    if (!pixels) {
        if (texture) {
            gl.DeleteTextures(1, &texture);
        }
        texture = 0;
        haveWidth = haveHeight = 0;
        return;
    }
    if (!texture || width != haveWidth || height != haveHeight) {
        if (texture) {
            gl.DeleteTextures(1, &texture);
        }
        gl.GenTextures(1, &texture);
        gl.BindTexture(GL_TEXTURE_2D, texture);
        gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        haveWidth = width;
        haveHeight = height;
    }
    gl.BindTexture(GL_TEXTURE_2D, texture);
    // (each time: one texture may be given pictures wanting either, the window layer's touch controls and side art)
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    gl.PixelStorei(GL_UNPACK_ROW_LENGTH, width);
    gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    gl.BindTexture(GL_TEXTURE_2D, 0);
}

void Shading::Lay(uint32_t texture, int x, int y, int w, int h, int turn, bool blend) {
    if (!m_program) {
        // The whole rectangle from three corners, the texture's first row at its top, turned
#ifdef __ANDROID__
        const char *version = "#version 300 es\nprecision highp float;\nprecision highp sampler2D;\n";
#else
        const char *version = "#version 330 core\n";
#endif
        const char *vertex = "out vec2 uv;\n"
                             "void main() {\n"
                             "    vec2 at = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
                             "    uv = vec2(at.x, 1.0 - at.y);\n"
                             "    gl_Position = vec4(at * 2.0 - 1.0, 0.0, 1.0);\n"
                             "}\n";
        // (a quarter turn clockwise shows at the rectangle's (u, v), v from its top, the texture's (v, 1 - u): as
        // port/main.cpp's Turn turns the board's picture)
        const char *fragment = "in vec2 uv;\nuniform sampler2D picture;\nuniform int turn;\nout vec4 colour;\n"
                               "void main() {\n"
                               "    vec2 at = turn == 1 ? vec2(uv.y, 1.0 - uv.x) : turn == 2 ? vec2(1.0 - uv.x, 1.0 - uv.y)\n"
                               "            : turn == 3 ? vec2(1.0 - uv.y, uv.x) : uv;\n"
                               "    colour = texture(picture, at);\n"
                               "}\n";
        auto compile = [&](GLenum kind, const char *body) {
            const GLuint shader = gl.CreateShader(kind);
            const char *parts[] = {version, body};
            gl.ShaderSource(shader, 2, parts, nullptr);
            gl.CompileShader(shader);
            return shader;
        };
        const GLuint v = compile(GL_VERTEX_SHADER, vertex), f = compile(GL_FRAGMENT_SHADER, fragment);
        m_program = gl.CreateProgram();
        gl.AttachShader(m_program, v);
        gl.AttachShader(m_program, f);
        gl.LinkProgram(m_program);
        gl.DeleteShader(v);
        gl.DeleteShader(f);
        gl.GenVertexArrays(1, &m_array);
    }
    gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
    gl.Viewport(x, y, w, h);
    gl.UseProgram(m_program);
    gl.BindVertexArray(m_array);
    gl.ActiveTexture(GL_TEXTURE0);
    gl.BindTexture(GL_TEXTURE_2D, texture);
    gl.Uniform1i(gl.GetUniformLocation(m_program, "picture"), 0);
    gl.Uniform1i(gl.GetUniformLocation(m_program, "turn"), turn);
    if (blend) {
        gl.Enable(GL_BLEND);
        gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.Disable(GL_BLEND);
    gl.BindTexture(GL_TEXTURE_2D, 0);
    gl.BindVertexArray(0);
    gl.UseProgram(0);
}

// One pass of the backdrop's program from the texture `from` into m_bd[frameIndex] (its size w x h), or, frameIndex -1,
// into the window (w x h): across the picture `turn` quarter turns clockwise (as Lay), `map` the part of it drawn
// (port/backdrop.h's BackdropCover), the taps `stepX`, `stepY` apart in uv (none: a plain copy), `bright` how bright.
// The textures keep the picture's first row first: their passes read it upside down (what is drawn into a texture
// is stored from the foot up)
void Shading::BackdropPass(uint32_t from, int frameIndex, int w, int h, int turn, float stepX, float stepY, float bright, const float *map) {
    if (m_vk) {
        m_vk->Lay(from, frameIndex < 0 ? 0 : m_bd[frameIndex], 0, 0, w, h,
            {{stepX, stepY, bright, 0}, {map[0], map[1], map[2], map[3]}, turn, 0}, false);
        return;
    }
    if (!m_bdProgram) {
#ifdef __ANDROID__
        const char *version = "#version 300 es\nprecision highp float;\nprecision highp sampler2D;\n";
#else
        const char *version = "#version 330 core\n";
#endif
        const char *vertex = "out vec2 uv;\n"
                             "void main() {\n"
                             "    vec2 at = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
                             "    uv = vec2(at.x, 1.0 - at.y);\n"
                             "    gl_Position = vec4(at * 2.0 - 1.0, 0.0, 1.0);\n"
                             "}\n";
        const char *fragment = "in vec2 uv;\nuniform sampler2D picture;\nuniform int turn;\nuniform int flip;\n"
                               "uniform vec4 blur;\nuniform vec4 map;\nout vec4 colour;\n"
                               "vec3 tap(vec2 d) {\n"
                               "    vec2 a = vec2(uv.x, flip == 1 ? 1.0 - uv.y : uv.y) * map.xy + map.zw + d;\n"
                               "    vec2 at = turn == 1 ? vec2(a.y, 1.0 - a.x) : turn == 2 ? vec2(1.0 - a.x, 1.0 - a.y)\n"
                               "            : turn == 3 ? vec2(1.0 - a.y, a.x) : a;\n"
                               "    return texture(picture, at).rgb;\n"
                               "}\n"
                               "void main() {\n"
                               "    vec3 c = tap(vec2(0.0));\n"
                               "    if (blur.x != 0.0 || blur.y != 0.0) {\n"
                               "        float w[5] = float[5](0.2270270270, 0.1945945946, 0.1216216216, 0.0540540541, 0.0162162162);\n"
                               "        c *= w[0];\n"
                               "        for (int i = 1; i < 5; i++) {\n"
                               "            vec2 d = blur.xy * float(i);\n"
                               "            c += (tap(d) + tap(-d)) * w[i];\n"
                               "        }\n"
                               "    }\n"
                               "    colour = vec4(c * blur.z, 1.0);\n"
                               "}\n";
        auto compile = [&](GLenum kind, const char *body) {
            const GLuint shader = gl.CreateShader(kind);
            const char *parts[] = {version, body};
            gl.ShaderSource(shader, 2, parts, nullptr);
            gl.CompileShader(shader);
            return shader;
        };
        const GLuint v = compile(GL_VERTEX_SHADER, vertex), f = compile(GL_FRAGMENT_SHADER, fragment);
        m_bdProgram = gl.CreateProgram();
        gl.AttachShader(m_bdProgram, v);
        gl.AttachShader(m_bdProgram, f);
        gl.LinkProgram(m_bdProgram);
        gl.DeleteShader(v);
        gl.DeleteShader(f);
        if (!m_array) {
            gl.GenVertexArrays(1, &m_array);
        }
    }
    gl.BindFramebuffer(GL_FRAMEBUFFER, frameIndex < 0 ? 0 : m_bdFrame[frameIndex]);
    gl.Viewport(0, 0, w, h);
    gl.UseProgram(m_bdProgram);
    gl.BindVertexArray(m_array);
    gl.ActiveTexture(GL_TEXTURE0);
    gl.BindTexture(GL_TEXTURE_2D, from);
    gl.Uniform1i(gl.GetUniformLocation(m_bdProgram, "picture"), 0);
    gl.Uniform1i(gl.GetUniformLocation(m_bdProgram, "turn"), turn);
    gl.Uniform1i(gl.GetUniformLocation(m_bdProgram, "flip"), frameIndex < 0 ? 0 : 1);
    gl.Uniform4f(gl.GetUniformLocation(m_bdProgram, "blur"), stepX, stepY, bright, 0);
    gl.Uniform4f(gl.GetUniformLocation(m_bdProgram, "map"), map[0], map[1], map[2], map[3]);
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.BindTexture(GL_TEXTURE_2D, 0);
    gl.BindVertexArray(0);
    gl.UseProgram(0);
}

void Shading::Backdrop(const SDL_FRect &where, int turn, int windowWidth, int windowHeight) {
    // (a quarter, then the size Side art blur blurs at, blurred there: port/gpu_base.cpp's BuildBackdrop)
    const int at = port::BackdropDivisor(m_backdropStrength);
    const int div[4] = {4, std::min(8, at), at, at};
    int w[4], h[4];
    for (int i = 0; i < 4; i++) {
        w[i] = std::max(8, static_cast<int>(where.w / static_cast<float>(div[i])));
        h[i] = std::max(8, static_cast<int>(where.h / static_cast<float>(div[i])));
        if (!m_bd[i] || m_bdW[i] != w[i] || m_bdH[i] != h[i]) {
            if (m_vk) {
                m_vk->Make(m_bd[i], w[i], h[i], true);
            } else {
                MakeTexture(m_bd[i], m_bdFrame[i], w[i], h[i], GL_LINEAR);
            }
            m_bdW[i] = w[i];
            m_bdH[i] = h[i];
        }
    }
    const float all[4] = {1, 1, 0, 0};
    BackdropPass(m_picture, 0, w[0], h[0], turn, 0, 0, 1, all);
    BackdropPass(m_bd[0], 1, w[1], h[1], 0, 0, 0, 1, all);
    BackdropPass(m_bd[1], 2, w[2], h[2], 0, 0, 0, 1, all);
    const float sx = 1.0f / static_cast<float>(w[2]), sy = 1.0f / static_cast<float>(h[2]);
    BackdropPass(m_bd[2], 3, w[3], h[3], 0, sx, 0, 1, all);
    BackdropPass(m_bd[3], 2, w[2], h[2], 0, 0, sy, 1, all);
    BackdropPass(m_bd[2], 3, w[3], h[3], 0, sx, 0, 1, all);
    BackdropPass(m_bd[3], 2, w[2], h[2], 0, 0, sy, 1, all);
    float map[4];
    port::BackdropCover(where.w, where.h, static_cast<float>(windowWidth), static_cast<float>(windowHeight), map);
    BackdropPass(m_bd[2], -1, windowWidth, windowHeight, 0, 0, 0, port::kBackdropBright, map);
}

void Shading::Keep() {
    const int width = m_windowWidth, height = m_windowHeight;
    std::vector<uint32_t> rows(static_cast<size_t>(width) * height);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    gl.PixelStorei(GL_PACK_ALIGNMENT, 4);
    gl.ReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rows.data());
    m_last.resize(rows.size());
    for (int y = 0; y < height; y++) {
        std::copy_n(&rows[static_cast<size_t>(height - 1 - y) * width], width, &m_last[static_cast<size_t>(y) * width]);
    }
    m_lastWidth = width;
    m_lastHeight = height;
}

bool Shading::ReadBack(std::vector<uint32_t> &pixels, int &width, int &height) {
    Wait();
    pixels = m_last;
    width = m_lastWidth;
    height = m_lastHeight;
    return !m_last.empty();
}

// ---- HDR (shared/slug_hdr.h): the picture, what the shaders made of it, and what is laid over it, in one pass into a
// texture Of the window's size, read back into the presenter's hands. OpenGL has a small window of its own, never seen:
// the game's is Vulkan's
void *Shading::Native(SDL_Window *window) {
#ifdef _WIN32
    return window ? SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr)
                  : nullptr;
#else
    return window; // slug_hdr_vk.cpp's OS part makes the surface of it
#endif
}

#if SDL_MAJOR_VERSION == 2
// SDL 2 says that the player closed the program only when its last window is closed, and ours stays
static int SDLCALL HdrClosed(void *, SDL_Event *event) {
    if (event->type == SDL_WINDOWEVENT && event->window.event == SDL_WINDOWEVENT_CLOSE) {
        SDL_Event quit;
        SDL_zero(quit);
        quit.type = SDL_QUIT;
        SDL_PushEvent(&quit);
    }
    return 1;
}
#endif

bool Shading::OpenHdr(SDL_Window *window, const slughdr::Look &look, std::string &error) {
    m_look = look;
    // gamescope lists it once the window fills the screen, which a window just made may take a moment to: up to half a
    // second
    for (int tries = slughdr::Offered(Native(window)) == slughdr::Offer::Unknown ? 10 : 1; !m_hdr; tries--) {
        m_hdr = slughdr::MakePresenter();
        if (m_hdr->Open(Native(window), error)) {
            break;
        }
        m_hdr.reset();
        if (tries <= 1) {
            return false;
        }
        SDL_PumpEvents();
        SDL_Delay(50);
    }
#if SDL_MAJOR_VERSION == 2
    m_glWindow = SDL_CreateWindow("", 0, 0, 16, 16, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    SDL_AddEventWatch(HdrClosed, nullptr);
#else
    m_glWindow = SDL_CreateWindow("", 16, 16, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
#endif
    if (!m_glWindow) {
        error = SDL_GetError();
        CloseHdr();
        return false;
    }
    return true;
}

void Shading::CloseHdr() {
    if (!m_hdr) {
        return;
    }
    m_hdr.reset();
#if SDL_MAJOR_VERSION == 2
    SDL_DelEventWatch(HdrClosed, nullptr);
#endif
    if (m_glWindow && m_glWindow != m_window) {
        SDL_DestroyWindow(m_glWindow);
    }
    m_glWindow = nullptr;
    m_canvas = m_canvasFrame = m_menu = m_hdrProgram = 0;
    m_canvasWidth = m_canvasHeight = m_menuWidth = m_menuHeight = 0;
    m_under.clear();
}

bool Shading::Broken() {
    Wait();
    return (m_hdr && m_hdr->lost) || (m_vk && m_vk->lost);
}

void Shading::SetLook(const slughdr::Look &look) {
    Wait();
    m_look = look;
}

void Shading::SetUnder(const uint32_t *under, int width, int height, const uint32_t *game, int gameWidth,
    int gameHeight, const SDL_FRect &where) {
    Wait();
    if (!Hdr()) {
        return;
    }
    m_under.assign(under, under + static_cast<size_t>(width) * height);
    m_underGame.assign(game, game + static_cast<size_t>(gameWidth) * gameHeight);
    m_underWidth = width;
    m_gameWidth = gameWidth;
    m_gameHeight = gameHeight;
    m_underAt = where;
}

void Shading::ShowHdr(const uint32_t *pixels, int width, int height, const SDL_FRect &where, bool shade, bool overlay) {
    const int windowWidth = m_windowWidth, windowHeight = m_windowHeight;
    uint32_t *to = nullptr;
    if (m_vk) {
        if (windowWidth < 1 || windowHeight < 1) {
            m_under.clear();
            return; // minimised
        }
    } else {
        m_hdr->keep = keepLast;
        to = m_hdr->Begin(windowWidth, windowHeight);
        if (!to) {
            m_under.clear();
            return;
        }
        SDL_GL_MakeCurrent(m_glWindow, m_context);
        gl.Disable(GL_SCISSOR_TEST);
    }

    struct Place {
        int x, y, w, h;

        explicit Place(const SDL_FRect &r)
            : x(static_cast<int>(std::lround(r.x))), y(static_cast<int>(std::lround(r.y))),
              w(static_cast<int>(std::lround(r.x + r.w)) - x), h(static_cast<int>(std::lround(r.y + r.h)) - y) {}
    };

    // The menu is plain, at paper white; where it left the picture under it as it was, the game itself is shown, as in
    // play
    const size_t count = static_cast<size_t>(width) * height;
    const bool under = !shade && m_under.size() == count && m_underWidth == width;
    const Place at(under ? m_underAt : where), menuAt(where);
    if (!shade) {
        std::vector<uint32_t> &menu = m_menuPixels;
        menu.resize(count);
        const int left = at.x - menuAt.x, top = at.y - menuAt.y;
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                const size_t i = static_cast<size_t>(y) * width + x;
                const bool game = under && ((pixels[i] ^ m_under[i]) & 0xFFFFFFu) == 0 && x >= left &&
                    x < left + at.w && y >= top && y < top + at.h;
                menu[i] = game ? 0 : pixels[i] | 0xFF000000u;
            }
        }
        TextureNow(m_menu, m_menuWidth, m_menuHeight, menu.data(), width, height,
            width == menuAt.w && height == menuAt.h ? GL_NEAREST : GL_LINEAR);
    }
    const bool game = (shade || under) && at.w > 0 && at.h > 0;
    GLuint drawn = 0;
    if (game) {
        Upload(shade ? pixels : m_underGame.data(), shade ? width : m_gameWidth, shade ? height : m_gameHeight);
    }
    m_under.clear();
    if (m_vk && !m_vk->Begin(windowWidth, windowHeight)) { // What was uploaded goes with it
        return;
    }
    if (game) {
        drawn = Draw(at.w, at.h, false, true); // none to draw with: the picture itself
    }
    const GLuint textures[4] = {drawn, overlay ? m_overlay : 0, m_layer, shade ? 0 : m_menu};
#ifdef __APPLE__
    const slughdr::Numbers n(slughdr::Fits(m_look));
#else
    const slughdr::Numbers n(m_look);
#endif
    const vk::Light numbers = {
        {static_cast<float>(at.x), static_cast<float>(at.y), static_cast<float>(std::max(at.w, 1)),
            static_cast<float>(std::max(at.h, 1))},
        {static_cast<float>(std::max(m_drawnWidth, 1)), static_cast<float>(std::max(m_drawnHeight, 1)),
            static_cast<float>(m_drawnKind), drawn ? 1.0f : 0.0f},
        {textures[1] ? 1.0f : 0.0f, textures[2] ? 1.0f : 0.0f, textures[3] ? 1.0f : 0.0f, 0},
        {static_cast<float>(menuAt.x), static_cast<float>(menuAt.y), static_cast<float>(std::max(menuAt.w, 1)),
            static_cast<float>(std::max(menuAt.h, 1))},
        {n.paper, n.own, n.peak, n.gamma},
        {n.elbow, n.offset, n.wide, 0},
        {static_cast<float>(windowWidth), static_cast<float>(windowHeight), 0, 0},
    };
    const auto kept = [&](const std::vector<uint32_t> &shown, int shownWidth, int shownHeight) { // The checks'
        m_last = slughdr::Preview(shown, m_look.paper);
        m_lastWidth = shownWidth;
        m_lastHeight = shownHeight;
#ifdef SLUG_HDR_TEST
        if (const char *file = getenv("SLUG_HDR_DUMP")) { // tests: the surface's own numbers
            if (FILE *f = fopen(file, "wb")) {
                const int size[2] = {m_lastWidth, m_lastHeight};
                fwrite(size, 4, 2, f);
                fwrite(shown.data(), 4, shown.size(), f);
                fclose(f);
            }
        }
#endif
    };
    if (m_vk) {
        m_vk->InLight(textures, numbers);
        m_vk->Brightness(m_look.peak, m_look.paper);
        std::vector<uint32_t> shown;
        m_vk->Show(keepLast ? &shown : nullptr);
        if (keepLast && !shown.empty()) {
            kept(shown, windowWidth, windowHeight);
        }
        return;
    }
    if (!m_canvas || m_canvasWidth != windowWidth || m_canvasHeight != windowHeight) {
        MakeTexture(m_canvas, m_canvasFrame, windowWidth, windowHeight, GL_NEAREST, GL_RGB10_A2);
        m_canvasWidth = windowWidth;
        m_canvasHeight = windowHeight;
    }
    if (!m_hdrProgram) {
#ifdef __ANDROID__
        const char *version = "#version 300 es\nprecision highp float;\nprecision highp sampler2D;\n";
#else
        const char *version = "#version 330 core\n";
#endif
        const char *vertex = "void main() { gl_Position = vec4(float((gl_VertexID << 1) & 2) * 2.0 - 1.0, "
                             "float(gl_VertexID & 2) * 2.0 - 1.0, 0.0, 1.0); }\n";
        const auto compile = [&](GLenum kind, const char *body) {
            const GLuint shader = gl.CreateShader(kind);
            const char *parts[] = {version, body};
            gl.ShaderSource(shader, 2, parts, nullptr);
            gl.CompileShader(shader);
            return shader;
        };
        const GLuint v = compile(GL_VERTEX_SHADER, vertex), f = compile(GL_FRAGMENT_SHADER, slughdr::kFragment);
        m_hdrProgram = gl.CreateProgram();
        gl.AttachShader(m_hdrProgram, v);
        gl.AttachShader(m_hdrProgram, f);
        gl.LinkProgram(m_hdrProgram);
        gl.DeleteShader(v);
        gl.DeleteShader(f);
    }
    if (!m_array) {
        gl.GenVertexArrays(1, &m_array);
    }
    gl.BindFramebuffer(GL_FRAMEBUFFER, m_canvasFrame);
    gl.Viewport(0, 0, windowWidth, windowHeight);
    gl.Disable(GL_BLEND);
    gl.UseProgram(m_hdrProgram);
    gl.BindVertexArray(m_array);
    const char *const names[4] = {"picture", "overlay", "layer", "menu"};
    for (int i = 0; i < 4; i++) {
        gl.ActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(i));
        gl.BindTexture(GL_TEXTURE_2D, textures[i]);
        gl.Uniform1i(gl.GetUniformLocation(m_hdrProgram, names[i]), i);
    }
    const auto give = [&](const char *name, const float (&v)[4]) {
        gl.Uniform4f(gl.GetUniformLocation(m_hdrProgram, name), v[0], v[1], v[2], v[3]);
    };
    give("at", numbers.at);
    give("size", numbers.size);
    give("has", numbers.has);
    give("menuAt", numbers.menuAt);
    give("look", numbers.look);
    give("curve", numbers.curve);
    give("screen", numbers.screen);
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
    for (int i = 3; i >= 0; i--) {
        gl.ActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(i));
        gl.BindTexture(GL_TEXTURE_2D, 0);
    }
    gl.BindVertexArray(0);
    gl.UseProgram(0);
    gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, m_canvasFrame);
    gl.PixelStorei(GL_PACK_ALIGNMENT, 4);
    gl.ReadPixels(0, 0, windowWidth, windowHeight, GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV, to);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    m_hdr->End(m_look);
    if (keepLast && !m_hdr->kept.empty()) {
        kept(m_hdr->kept, m_hdr->keptWidth, m_hdr->keptHeight);
    }
}

} // namespace port
