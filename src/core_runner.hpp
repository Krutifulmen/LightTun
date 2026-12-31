
#pragma once
#include <string>
#include <filesystem>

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
    static std::string findSingBox() {
        namespace fs = std::filesystem;
#ifdef _WIN32
        const char* candidates[] = {"sing-box.exe", "cores/windows-amd64/sing-box.exe"};
#else
        const char* candidates[] = {"./sing-box", "sing-box", "cores/linux-amd64/sing-box"};
#endif
        for (const char* p : candidates) {
            if (fs::exists(p)) return p;
        }
        return {};
    }

    bool start(const std::string& corePath, const std::string& configPath) {
        stop();
        if (corePath.empty()) return false;

#ifdef _WIN32
        std::string cmd = "\"" + corePath + "\" run -c \"" + configPath + "\"";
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
            execl(corePath.c_str(), corePath.c_str(), "run", "-c", configPath.c_str(), nullptr);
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
