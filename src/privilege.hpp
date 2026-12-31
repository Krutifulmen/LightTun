#pragma once
#include <string>
#include <vector>
#include <cstdlib>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <unistd.h>
#endif

class PrivilegeManager {
public:
    static bool isElevated() {
#ifdef _WIN32
        BOOL elevated = FALSE;
        HANDLE token = nullptr;
        if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
            TOKEN_ELEVATION elevation{};
            DWORD size = sizeof(elevation);
            if (GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size)) {
                elevated = elevation.TokenIsElevated;
            }
            CloseHandle(token);
        }
        return elevated != FALSE;
#else
        return geteuid() == 0;
#endif
    }

    static std::string currentExecutablePath() {
#ifdef _WIN32
        wchar_t buf[MAX_PATH]{};
        DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
        if (len == 0) return {};
        int needed = WideCharToMultiByte(CP_UTF8, 0, buf, (int)len, nullptr, 0, nullptr, nullptr);
        std::string out(needed, '\0');
        WideCharToMultiByte(CP_UTF8, 0, buf, (int)len, out.data(), needed, nullptr, nullptr);
        return out;
#else
        char buf[4096]{};
        ssize_t len = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
        if (len <= 0) return {};
        buf[len] = '\0';
        return std::string(buf);
#endif
    }

    // Перезапускает текущее приложение с правами администратора / root
    static bool relaunchElevated(const std::string& extraArgs = "--tun") {
        if (isElevated()) return true;
        std::string exe = currentExecutablePath();
        if (exe.empty()) return false;

#ifdef _WIN32
        std::wstring wExe(exe.begin(), exe.end());
        std::wstring wArgs(extraArgs.begin(), extraArgs.end());

        SHELLEXECUTEINFOW sei{};
        sei.cbSize = sizeof(sei);
        sei.lpVerb = L"runas";
        sei.lpFile = wExe.c_str();
        sei.lpParameters = wArgs.c_str();
        sei.nShow = SW_SHOWNORMAL;

        return ShellExecuteExW(&sei) != FALSE;
#else
        std::string cmd = "pkexec \"" + exe + "\" " + extraArgs;
        return std::system(cmd.c_str()) == 0;
#endif
    }

    // Запускает бинарник ядра (например, sing-box) с правами для TUN
    static bool runCoreElevated(const std::string& corePath, const std::string& args) {
#ifdef _WIN32
        std::wstring wExe(corePath.begin(), corePath.end());
        std::wstring wArgs(args.begin(), args.end());

        SHELLEXECUTEINFOW sei{};
        sei.cbSize = sizeof(sei);
        sei.lpVerb = L"runas";
        sei.lpFile = wExe.c_str();
        sei.lpParameters = wArgs.c_str();
        sei.nShow = SW_HIDE;

        return ShellExecuteExW(&sei) != FALSE;
#else
        if (isElevated()) {
            std::string cmd = "\"" + corePath + "\" " + args + " &";
            return std::system(cmd.c_str()) == 0;
        }
        std::string cmd = "pkexec \"" + corePath + "\" " + args + " &";
        return std::system(cmd.c_str()) == 0;
#endif
    }
};
