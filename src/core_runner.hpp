#pragma once
#include <string>
#include <filesystem>
#include "settings.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#endif

class CoreRunner {
#ifdef _WIN32
    PROCESS_INFORMATION pi_{};
    bool running_ = false;
#else
    pid_t pid_ = -1;
#endif

public:
    static std::string findCore(CoreEngine engine) {
        namespace fs = std::filesystem;
#ifdef _WIN32
        if (engine == CoreEngine::Xray) {
            const char* candidates[] = {"xray.exe", "cores/windows-amd64/xray.exe"};
            for (const char* p : candidates) if (fs::exists(p)) return p;
        } else {
            const char* candidates[] = {"sing-box.exe", "cores/windows-amd64/sing-box.exe"};
            for (const char* p : candidates) if (fs::exists(p)) return p;
        }
#else
        if (engine == CoreEngine::Xray) {
            const char* candidates[] = {"./xray", "xray", "cores/linux-amd64/xray"};
            for (const char* p : candidates) if (fs::exists(p)) return p;
        } else {
            const char* candidates[] = {"./sing-box", "sing-box", "cores/linux-amd64/sing-box"};
            for (const char* p : candidates) if (fs::exists(p)) return p;
        }
#endif
        return {};
    }

    static bool hasWintun() {
#ifdef _WIN32
        namespace fs = std::filesystem;
        return fs::exists("wintun.dll") || fs::exists("cores/windows-amd64/wintun.dll");
#else
        return true;
#endif
    }

    bool start(CoreEngine engine, const std::string& corePath, const std::string& configPath) {
        stop();
        if (corePath.empty()) return false;

        std::string subcmd = (engine == CoreEngine::Xray) ? "-config" : "run -c";

#ifdef _WIN32
        std::string cmd = (engine == CoreEngine::Xray)
            ? ("\"" + corePath + "\" -config \"" + configPath + "\"")
            : ("\"" + corePath + "\" run -c \"" + configPath + "\"");
        std::wstring wCmd(cmd.begin(), cmd.end());
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        if (!CreateProcessW(nullptr, wCmd.data(), nullptr, nullptr, FALSE,
                           CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &si, &pi_)) {
            return false;
        }
        running_ = true;
        return true;
#else
        pid_ = fork();
        if (pid_ < 0) return false;
        if (pid_ == 0) {
            if (engine == CoreEngine::Xray) {
                execl(corePath.c_str(), corePath.c_str(), "-config", configPath.c_str(), nullptr);
            } else {
                execl(corePath.c_str(), corePath.c_str(), "run", "-c", configPath.c_str(), nullptr);
            }
            _exit(127);
        }
        return true;
#endif
    }

    void stop() {
#ifdef _WIN32
        if (running_) {
            TerminateProcess(pi_.hProcess, 0);
            WaitForSingleObject(pi_.hProcess, 3000);
            CloseHandle(pi_.hProcess);
            CloseHandle(pi_.hThread);
            pi_ = {};
            running_ = false;
        }
#else
        if (pid_ > 0) {
            kill(pid_, SIGTERM);
            waitpid(pid_, nullptr, 0);
            pid_ = -1;
        }
#endif
    }

    ~CoreRunner() { stop(); }
};
