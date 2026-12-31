#pragma once
#include <string>
#include <vector>
#include <fstream>
#include <algorithm>
#include <ctime>
#include <nlohmann/json.hpp>

enum class CoreEngine {
    SingBox,
    Xray
};

struct SavedSubscription {
    std::string name;
    std::string url;
    int selected_node = 0;
    int update_interval_hours = 12;
    long long last_updated = 0;
    long long upload = 0;
    long long download = 0;
    long long total = 0;
    long long expire = 0;
    std::string announce;
    std::vector<std::string> raw_links;
};

struct AppSettings {
    std::vector<SavedSubscription> subscriptions;
    int active_sub = 0;
    bool tun_mode = false;
    bool auto_update = true;
    int proxy_port = 10808;
    std::string language = "en"; // "en" or "ru"
    CoreEngine core_engine = CoreEngine::SingBox;
    bool show_node_details = true;
    bool check_updates_on_start = true;

    static AppSettings load(const std::string& path = "lighttun_settings.json") {
        AppSettings s;
        std::ifstream f(path);
        if (!f.is_open()) return s;
        try {
            nlohmann::json j;
            f >> j;
            s.active_sub = j.value("active_sub", 0);
            s.tun_mode = j.value("tun_mode", false);
            s.auto_update = j.value("auto_update", true);
            s.proxy_port = j.value("proxy_port", 10808);
            s.language = j.value("language", "en");
            std::string eng = j.value("core_engine", "sing-box");
            s.core_engine = (eng == "xray") ? CoreEngine::Xray : CoreEngine::SingBox;
            s.show_node_details = j.value("show_node_details", true);
            s.check_updates_on_start = j.value("check_updates_on_start", true);

            if (j.contains("subscriptions") && j["subscriptions"].is_array()) {
                for (const auto& item : j["subscriptions"]) {
                    SavedSubscription sub;
                    sub.name = item.value("name", "");
                    sub.url = item.value("url", "");
                    sub.selected_node = item.value("selected_node", 0);
                    sub.update_interval_hours = item.value("update_interval_hours", 12);
                    sub.last_updated = item.value("last_updated", 0LL);
                    sub.upload = item.value("upload", 0LL);
                    sub.download = item.value("download", 0LL);
                    sub.total = item.value("total", 0LL);
                    sub.expire = item.value("expire", 0LL);
                    sub.announce = item.value("announce", "");
                    if (item.contains("raw_links") && item["raw_links"].is_array()) {
                        for (const auto& l : item["raw_links"]) {
                            if (l.is_string()) sub.raw_links.push_back(l.get<std::string>());
                        }
                    }
                    if (!sub.url.empty()) {
                        s.subscriptions.push_back(std::move(sub));
                    }
                }
            }

            // Обратная совместимость со старым форматом (один sub_url)
            if (s.subscriptions.empty() && j.contains("sub_url") && j["sub_url"].is_string()) {
                std::string oldUrl = j["sub_url"].get<std::string>();
                if (!oldUrl.empty()) {
                    SavedSubscription sub;
                    sub.name = "Sub 1";
                    sub.url = oldUrl;
                    sub.selected_node = j.value("selected_node", 0);
                    sub.update_interval_hours = j.value("update_interval_hours", 12);
                    sub.last_updated = j.value("last_updated", 0LL);
                    s.subscriptions.push_back(std::move(sub));
                }
            }

            if (s.active_sub < 0 || s.active_sub >= static_cast<int>(s.subscriptions.size())) {
                s.active_sub = 0;
            }
        } catch (...) {}
        return s;
    }

    void save(const std::string& path = "lighttun_settings.json") const {
        nlohmann::json subsJson = nlohmann::json::array();
        for (const auto& sub : subscriptions) {
            subsJson.push_back({
                {"name", sub.name},
                {"url", sub.url},
                {"selected_node", sub.selected_node},
                {"update_interval_hours", sub.update_interval_hours},
                {"last_updated", sub.last_updated},
                {"upload", sub.upload},
                {"download", sub.download},
                {"total", sub.total},
                {"expire", sub.expire},
                {"announce", sub.announce},
                {"raw_links", sub.raw_links}
            });
        }
        nlohmann::json j = {
            {"subscriptions", subsJson},
            {"active_sub", active_sub},
            {"tun_mode", tun_mode},
            {"auto_update", auto_update},
            {"proxy_port", proxy_port},
            {"language", language},
            {"core_engine", core_engine == CoreEngine::Xray ? "xray" : "sing-box"},
            {"show_node_details", show_node_details},
            {"check_updates_on_start", check_updates_on_start}
        };
        std::ofstream f(path);
        if (f.is_open()) f << j.dump(2);
    }

    const SavedSubscription* current() const {
        if (subscriptions.empty()) return nullptr;
        int idx = std::clamp(active_sub, 0, static_cast<int>(subscriptions.size()) - 1);
        return &subscriptions[idx];
    }

    SavedSubscription* current() {
        if (subscriptions.empty()) return nullptr;
        int idx = std::clamp(active_sub, 0, static_cast<int>(subscriptions.size()) - 1);
        return &subscriptions[idx];
    }

    int upsertSubscription(const std::string& url, const std::string& title = "") {
        for (int i = 0; i < static_cast<int>(subscriptions.size()); ++i) {
            if (subscriptions[i].url == url) {
                if (!title.empty()) subscriptions[i].name = title;
                active_sub = i;
                return i;
            }
        }
        SavedSubscription sub;
        sub.url = url;
        sub.name = title.empty() ? ("Sub " + std::to_string(subscriptions.size() + 1)) : title;
        subscriptions.push_back(std::move(sub));
        active_sub = static_cast<int>(subscriptions.size()) - 1;
        return active_sub;
    }

    bool needsUpdate(int idx) const {
        if (!auto_update || idx < 0 || idx >= static_cast<int>(subscriptions.size())) return false;
        const auto& sub = subscriptions[idx];
        if (sub.url.empty()) return false;
        long long now = static_cast<long long>(std::time(nullptr));
        long long intervalSec = static_cast<long long>((std::max)(1, sub.update_interval_hours)) * 3600LL;
        return (now - sub.last_updated) >= intervalSec;
    }
};
