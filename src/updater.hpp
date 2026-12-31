#pragma once
#include <string>
#include <curl/curl.h>
#include <nlohmann/json.hpp>

struct UpdateInfo {
    bool checked = false;
    bool has_update = false;
    std::string current_version = "1.0.0";
    std::string latest_version;
    std::string html_url = "https://github.com/Krutifulmen/LightTun/releases";
};

class UpdateChecker {
    static size_t WriteCb(void* contents, size_t size, size_t nmemb, std::string* s) {
        s->append(static_cast<char*>(contents), size * nmemb);
        return size * nmemb;
    }

    static std::string normalizeTag(std::string v) {
        if (!v.empty() && (v[0] == 'v' || v[0] == 'V')) v.erase(0, 1);
        return v;
    }

public:
    static UpdateInfo check(const std::string& currentVersion = "1.0.0") {
        UpdateInfo info;
        info.current_version = currentVersion;

        CURL* curl = curl_easy_init();
        if (!curl) return info;

        std::string body;
        curl_easy_setopt(curl, CURLOPT_URL, "https://api.github.com/repos/Krutifulmen/LightTun/releases/latest");
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "LightTun/1.0.0");
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);

        CURLcode res = curl_easy_perform(curl);
        curl_easy_cleanup(curl);
        if (res != CURLE_OK) return info;

        try {
            auto j = nlohmann::json::parse(body);
            std::string tag = j.value("tag_name", "");
            std::string url = j.value("html_url", info.html_url);
            if (!tag.empty()) {
                info.checked = true;
                info.latest_version = normalizeTag(tag);
                info.html_url = url;
                info.has_update = (info.latest_version != normalizeTag(currentVersion));
            }
        } catch (...) {}

        return info;
    }
};
