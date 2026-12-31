#pragma once
#include <string>
#include <cstdlib>

#ifdef _WIN32
#include <windows.h>
#include <wininet.h>
#endif

class ProxyManager {
public:
    static bool setSystemProxy(bool enable, const std::string& host = "127.0.0.1", int port = 10808) {
#ifdef _WIN32
        HKEY hKey;
        const char* path = "Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings";
        if (RegOpenKeyExA(HKEY_CURRENT_USER, path, 0, KEY_WRITE, &hKey) != ERROR_SUCCESS)
            return false;

        DWORD val = enable ? 1 : 0;
        RegSetValueExA(hKey, "ProxyEnable", 0, REG_DWORD, (const BYTE*)&val, sizeof(val));

        if (enable) {
            std::string server = host + ":" + std::to_string(port);
            RegSetValueExA(hKey, "ProxyServer", 0, REG_SZ, (const BYTE*)server.c_str(), server.size() + 1);
            const char* overrideStr = "localhost;127.*;10.*;192.168.*;<local>";
            RegSetValueExA(hKey, "ProxyOverride", 0, REG_SZ, (const BYTE*)overrideStr, strlen(overrideStr) + 1);
        }
        RegCloseKey(hKey);

        InternetSetOptionA(nullptr, INTERNET_OPTION_SETTINGS_CHANGED, nullptr, 0);
        InternetSetOptionA(nullptr, INTERNET_OPTION_REFRESH, nullptr, 0);
        return true;
#else
        // GNOME / GTK
        if (enable) {
            std::string cmd = "gsettings set org.gnome.system.proxy mode 'manual' && "
                              "gsettings set org.gnome.system.proxy.http host '" + host + "' && "
                              "gsettings set org.gnome.system.proxy.http port " + std::to_string(port) + " && "
                              "gsettings set org.gnome.system.proxy.socks host '" + host + "' && "
                              "gsettings set org.gnome.system.proxy.socks port " + std::to_string(port);
            return std::system(cmd.c_str()) == 0;
        } else {
            return std::system("gsettings set org.gnome.system.proxy mode 'none'") == 0;
        }
#endif
    }
};
