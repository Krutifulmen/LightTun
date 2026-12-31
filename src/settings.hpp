#pragma once
#include <string>
#include <fstream>
#include <algorithm>
#include <ctime>
#include <nlohmann/json.hpp>

struct AppSettings {
    std::string sub_url;
    int selected_node = 0;
    bool tun_mode = false;
    bool auto_update = true;
    int update_interval_hours = 12;
    long long last_updated = 0; // unix timestamp

    static AppSettings load(const std::string& path = "lighttun_settings.json") {
        AppSettings s;
        std::ifstream f(path);
        if (!f.is_open()) return s;
        try {
            nlohmann::json j;
            f >> j;
            s.sub_url = j.value("sub_url", "");
            s.selected_node = j.value("selected_node", 0);
            s.tun_mode = j.value("tun_mode", false);
            s.auto_update = j.value("auto_update", true);
            s.update_interval_hours = j.value("update_interval_hours", 12);
            s.last_updated = j.value("last_updated", 0LL);
        } catch (...) {}
        return s;
    }

    void save(const std::string& path = "lighttun_settings.json") const {
        nlohmann::json j = {
            {"sub_url", sub_url},
            {"selected_node", selected_node},
            {"tun_mode", tun_mode},
            {"auto_update", auto_update},
            {"update_interval_hours", update_interval_hours},
            {"last_updated", last_updated}
        };
        std::ofstream f(path);
        if (f.is_open()) f << j.dump(2);
    }

    bool needsUpdate() const {
        if (!auto_update || sub_url.empty()) return false;
        long long now = static_cast<long long>(std::time(nullptr));
        long long intervalSec = static_cast<long long>((std::max)(1, update_interval_hours)) * 3600LL;
        return (now - last_updated) >= intervalSec;
    }
};
