// SPDX-License-Identifier: GPL-3.0-only
// CRT output for the games: slug-go's side of slug-crt (../crt/crt.cpp), the program that switches the screen. It is
// not in the game's job, so it is still there to put the desktop back when the game or this program is killed: it ends
// when both have let go of its pipe. What the games get: ../../shared/slug_crt.h
#pragma once
#include "../../shared/slug_crt.h"
#include <cstdio>
#include <filesystem>
#include <string>
#ifndef _WIN32
#include <fcntl.h>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

class CrtLink {
public:
    struct Wish {
        int output = 0, monitor = 0, screen = 0, width = 320, height = 224;
        double rate = 59.185606;

        bool operator==(const Wish &o) const {
            return output == o.output && monitor == o.monitor && screen == o.screen && width == o.width &&
                height == o.height;
        }
    };

    // engine: where slug-crt is. user: the folder all games share. Both stay the same while the games go on.
    CrtLink(const std::filesystem::path &engine, const std::filesystem::path &user)
        : program(engine / ("slug-crt" SLUG_EXE)), known(std::filesystem::absolute(user) / "crt.txt") {}
    CrtLink(const CrtLink &) = delete;
    CrtLink &operator=(const CrtLink &) = delete;

    ~CrtLink() {
        Back();
        Drop();
    }

    // Is there a CRT output on this computer?
    static bool Possible(const std::filesystem::path &engine) {
#ifdef __APPLE__
        return false;
#else
        std::error_code error;
        return std::filesystem::exists(engine / ("slug-crt" SLUG_EXE), error);
#endif
    }

    // Before each start of a game: the screen as wished for, or the desktop. Asks only once for the same wish.
    bool On(const Wish &wish) {
        if (wish.output && done && wish == last) return on;
        Back();
        why.clear();
        last = wish;
        done = true;
        if (!wish.output || !Possible(program.parent_path())) return false;
        if (!Start()) {
            why = "The program for CRT output couldn't be started.";
            return false;
        }
        char line[128];
        snprintf(line, sizeof line, "make %d %d %d %d %.6f", wish.monitor, wish.screen, wish.width, wish.height,
            wish.rate);
        const std::string answer = Tell(line);
        if (answer.rfind("ok ", 0) == 0) {
            place = answer.substr(3);
            on = true;
        } else {
            why = answer.rfind("no ", 0) == 0 ? answer.substr(3) : "The program for CRT output didn't answer.";
            fprintf(stderr, "CRT output: %s\n", why.c_str());
            Drop();
        }
        return on;
    }

    // What the game is told
    void Environment(const std::filesystem::path &choices) {
        const bool possible = Possible(program.parent_path());
        const std::string now = std::to_string(last.output) + " " + std::to_string(last.monitor) + " " +
            std::to_string(last.screen);
        SetEnvironmentVariableA("SLUG_CRT_NOW", possible ? now.c_str() : nullptr);
        SetEnvironmentVariableW(L"SLUG_CRT_CHOICES", possible ? choices.c_str() : nullptr);
        SetEnvironmentVariableA("SLUG_CRT_WHY", why.empty() ? nullptr : why.c_str());
        why.clear(); // Said once
        if (!on) {
            SetEnvironmentVariableA("SLUG_CRT", nullptr);
            return;
        }
        const size_t word = place.rfind(' ');
        const std::string ask = place.substr(word + 1) == "ask" ? "1" : "0";
        SetEnvironmentVariableA("SLUG_CRT",
            (place.substr(0, word) + " " + ask + " " + std::to_string(Number(in)) + " " + std::to_string(Number(out)))
                .c_str());
    }

    // A game has ended. Its player may have said yes to the picture, or the desktop is back already.
    void Ended() {
        if (!on) return;
        const std::string now = Tell("asked");
        if (now == "ask" || now == "kept")
            place.replace(place.rfind(' ') + 1, std::string::npos, now);
        else
            on = done = false;
    }

    void Back() {
        if (on) Tell("back");
        on = done = false;
    }

private:
    const std::filesystem::path program, known;
    bool on = false, done = false;
    Wish last;
    std::string place, why;
#ifdef _WIN32
    using End = HANDLE;
    End in = nullptr, out = nullptr;
    HANDLE process = nullptr;

    static long long Number(End end) { return reinterpret_cast<intptr_t>(end); }

    bool Alive() const { return process && WaitForSingleObject(process, 0) == WAIT_TIMEOUT; }

    bool Start() {
        if (Alive()) return true;
        Drop();
        SECURITY_ATTRIBUTES inherited = {sizeof inherited, nullptr, TRUE};
        HANDLE its_in = nullptr, its_out = nullptr;
        if (!CreatePipe(&its_in, &out, &inherited, 0) || !CreatePipe(&in, &its_out, &inherited, 0)) return false;
        SetHandleInformation(in, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(out, HANDLE_FLAG_INHERIT, 0);
        // Only its two ends go to it. With ours, its input would never close; with the launcher's log, that would stay open.
        STARTUPINFOEXW startup = {};
        startup.StartupInfo.cb = sizeof startup;
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdInput = its_in;
        startup.StartupInfo.hStdOutput = its_out;
        HANDLE only[] = {its_in, its_out};
        alignas(16) char room[256];
        SIZE_T size = sizeof room;
        startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(room);
        PROCESS_INFORMATION started = {};
        std::wstring line = L"\"" + program.wstring() + L"\" \"" + known.wstring() + L"\"";
        bool fine = InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &size) &&
            UpdateProcThreadAttribute(
                startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, only, sizeof only, nullptr, nullptr);
        if (fine) {
            fine = CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, TRUE,
                       CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, program.parent_path().c_str(),
                       &startup.StartupInfo, &started) != 0;
            DeleteProcThreadAttributeList(startup.lpAttributeList);
        }
        CloseHandle(its_in);
        CloseHandle(its_out);
        if (!fine) return false;
        CloseHandle(started.hThread);
        process = started.hProcess;
        // From now on the games inherit ours.
        SetHandleInformation(in, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
        SetHandleInformation(out, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
        return true;
    }

    std::string Tell(const std::string &what) {
        const std::string line = what + "\n";
        DWORD count = 0;
        if (!out || !WriteFile(out, line.data(), static_cast<DWORD>(line.size()), &count, nullptr)) return "";
        std::string answer;
        for (const ULONGLONG until = GetTickCount64() + 20000; GetTickCount64() < until;) {
            DWORD there = 0;
            char c = 0;
            if (!PeekNamedPipe(in, nullptr, 0, nullptr, &there, nullptr)) return "";
            if (!there) {
                Sleep(5);
                continue;
            }
            if (!ReadFile(in, &c, 1, &count, nullptr) || count != 1) return "";
            if (c == '\n') return answer;
            if (c != '\r') answer += c;
        }
        return "";
    }

    void Drop() {
        for (HANDLE *one : {&in, &out}) {
            if (*one) CloseHandle(*one);
            *one = nullptr;
        }
        // The desktop is back when it has ended.
        if (process) {
            WaitForSingleObject(process, 5000);
            CloseHandle(process);
        }
        process = nullptr;
    }
#else
    using End = int;
    End in = -1, out = -1;
    pid_t process = 0;

    static long long Number(End end) { return end; }

    bool Alive() {
        if (process && waitpid(process, nullptr, WNOHANG) == process) process = 0;
        return process != 0;
    }

    bool Start() {
        if (Alive()) return true;
        Drop();
        int to[2] = {-1, -1}, from[2] = {-1, -1};
        const auto made = [](int *ends) {
            if (pipe(ends) != 0) return false;
            for (int i = 0; i < 2; i++) fcntl(ends[i], F_SETFD, FD_CLOEXEC);
            return true;
        };
        if (!made(to) || !made(from)) return false;
        const std::string path = program.string(), file = known.string(), folder = program.parent_path().string();
        process = fork();
        if (process == 0) {
            // Of its own, so that whatever ends the game and this program doesn't end it too
            setsid();
            dup2(to[0], 0);
            dup2(from[1], 1);
            if (chdir(folder.c_str()) == 0)
                execl(path.c_str(), path.c_str(), file.c_str(), static_cast<char *>(nullptr));
            _exit(127);
        }
        close(to[0]);
        close(from[1]);
        out = to[1];
        in = from[0];
        if (process < 0) {
            process = 0;
            return false;
        }
        signal(SIGPIPE, SIG_IGN);
        // From now on the games inherit ours.
        fcntl(in, F_SETFD, 0);
        fcntl(out, F_SETFD, 0);
        return true;
    }

    std::string Tell(const std::string &what) {
        const std::string line = what + "\n";
        if (out < 0 || write(out, line.data(), line.size()) != static_cast<ssize_t>(line.size())) return "";
        std::string answer;
        for (;;) {
            pollfd one = {in, POLLIN, 0};
            char c = 0;
            if (poll(&one, 1, 20000) != 1 || read(in, &c, 1) != 1) return "";
            if (c == '\n') return answer;
            answer += c;
        }
    }

    void Drop() {
        for (int *one : {&in, &out}) {
            if (*one >= 0) close(*one);
            *one = -1;
        }
        // The desktop is back when it has ended.
        for (int i = 0; i < 500 && Alive(); i++) usleep(10000);
        process = 0;
    }
#endif
};
