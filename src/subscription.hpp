#pragma once
#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <algorithm>
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include "base64.hpp"

enum class ProtocolType {
    Unknown,
    VLESS,
    Trojan,
    Shadowsocks,
    VMess
};

struct NodeConfig {
    ProtocolType protocol = ProtocolType::Unknown;
    std::string tag;
    std::string server;
    int port = 443;
    std::string uuid_or_pass;
    std::string method;         // ss / vmess security
    std::string network = "tcp"; // tcp, ws, grpc, xhttp/httpupgrade
    std::string security = "none"; // none, tls, reality
    std::string sni;
    std::string fp;
    std::string pbk;
    std::string sid;
    std::string path;
    std::string host;
    int alter_id = 0;
    std::string raw_link;
};

struct SubscriptionInfo {
    std::string title;
    std::string announce;
    long long upload = 0;
    long long download = 0;
    long long total = 0;
    long long expire = 0;
    int update_interval_hours = 12;
    std::vector<std::string> server_links;
    std::vector<NodeConfig> nodes;
};

class SubscriptionClient {
    static size_t WriteCallback(void* contents, size_t size, size_t nmemb, std::string* s) {
        s->append(static_cast<char*>(contents), size * nmemb);
        return size * nmemb;
    }

    static size_t HeaderCallback(char* buffer, size_t size, size_t nitems, std::map<std::string, std::string>* headers) {
        std::string line(buffer, size * nitems);
        auto pos = line.find(':');
        if (pos != std::string::npos) {
            std::string key = line.substr(0, pos);
            std::string val = line.substr(pos + 1);
            std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return std::tolower(c); });
            auto l = val.find_first_not_of(" \t\r\n");
            auto r = val.find_last_not_of(" \t\r\n");
            if (l != std::string::npos && r != std::string::npos) {
                (*headers)[key] = val.substr(l, r - l + 1);
            }
        }
        return size * nitems;
    }

    static std::string urlDecode(const std::string& s) {
        std::string out;
        out.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '%' && i + 2 < s.size()) {
                int hex = std::stoi(s.substr(i + 1, 2), nullptr, 16);
                out.push_back(static_cast<char>(hex));
                i += 2;
            } else if (s[i] == '+') {
                out.push_back(' ');
            } else {
                out.push_back(s[i]);
            }
        }
        return out;
    }

    static std::map<std::string, std::string> parseQuery(const std::string& q) {
        std::map<std::string, std::string> params;
        std::istringstream iss(q);
        std::string pair;
        while (std::getline(iss, pair, '&')) {
            auto eq = pair.find('=');
            if (eq != std::string::npos) {
                params[pair.substr(0, eq)] = urlDecode(pair.substr(eq + 1));
            }
        }
        return params;
    }

public:
    static NodeConfig parseLink(const std::string& link) {
        NodeConfig node;
        node.raw_link = link;

        auto schemePos = link.find("://");
        if (schemePos == std::string::npos) return node;
        std::string scheme = link.substr(0, schemePos);
        std::string rest = link.substr(schemePos + 3);

        std::string fragment;
        auto hashPos = rest.find('#');
        if (hashPos != std::string::npos) {
            fragment = urlDecode(rest.substr(hashPos + 1));
            rest = rest.substr(0, hashPos);
        }
        node.tag = fragment.empty() ? scheme : fragment;

        if (scheme == "vmess") {
            node.protocol = ProtocolType::VMess;
            try {
                auto j = nlohmann::json::parse(Base64::decode(rest));
                node.server = j.value("add", "");
                node.port = j.value("port", 443);
                node.uuid_or_pass = j.value("id", "");
                node.alter_id = j.value("aid", 0);
                node.method = j.value("scy", "auto");
                node.network = j.value("net", "tcp");
                node.host = j.value("host", "");
                node.path = j.value("path", "");
                node.sni = j.value("sni", node.host);
                std::string tls = j.value("tls", "");
                node.security = (tls == "tls") ? "tls" : "none";
                if (node.tag == "vmess" && j.contains("ps")) node.tag = j["ps"].get<std::string>();
            } catch (...) {
                node.protocol = ProtocolType::Unknown;
            }
            return node;
        }

        std::string queryStr;
        auto qPos = rest.find('?');
        if (qPos != std::string::npos) {
            queryStr = rest.substr(qPos + 1);
            rest = rest.substr(0, qPos);
        }
        auto params = parseQuery(queryStr);

        auto atPos = rest.rfind('@');
        if (atPos == std::string::npos) return node;
        std::string userInfo = rest.substr(0, atPos);
        std::string hostPort = rest.substr(atPos + 1);

        auto colonPos = hostPort.rfind(':');
        if (colonPos == std::string::npos) return node;
        node.server = hostPort.substr(0, colonPos);
        try {
            node.port = std::stoi(hostPort.substr(colonPos + 1));
        } catch (...) {
            node.port = 443;
        }

        if (scheme == "vless") {
            node.protocol = ProtocolType::VLESS;
            node.uuid_or_pass = userInfo;
        } else if (scheme == "trojan") {
            node.protocol = ProtocolType::Trojan;
            node.uuid_or_pass = urlDecode(userInfo);
            node.security = "tls";
        } else if (scheme == "ss") {
            node.protocol = ProtocolType::Shadowsocks;
            std::string decoded = userInfo;
            if (userInfo.find(':') == std::string::npos) {
                decoded = Base64::decode(userInfo);
            }
            auto c = decoded.find(':');
            if (c != std::string::npos) {
                node.method = decoded.substr(0, c);
                node.uuid_or_pass = decoded.substr(c + 1);
            }
        }

        if (params.count("type")) node.network = params["type"];
        if (params.count("security")) node.security = params["security"];
        if (params.count("sni")) node.sni = params["sni"];
        if (params.count("fp")) node.fp = params["fp"];
        if (params.count("pbk")) node.pbk = params["pbk"];
        if (params.count("sid")) node.sid = params["sid"];
        if (params.count("path")) node.path = params["path"];
        if (params.count("host")) node.host = params["host"];

        return node;
    }

    static SubscriptionInfo fetch(const std::string& url) {
        SubscriptionInfo info;
        std::string body;
        std::map<std::string, std::string> headers;

        CURL* curl = curl_easy_init();
        if (!curl) return info;

        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "LightTun/1.0 (sing-box; xray)");
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
        curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, HeaderCallback);
        curl_easy_setopt(curl, CURLOPT_HEADERDATA, &headers);
        CURLcode res = curl_easy_perform(curl);
        curl_easy_cleanup(curl);

        if (res != CURLE_OK) return info;

        if (headers.count("profile-title")) {
            std::string t = headers["profile-title"];
            if (t.rfind("base64:", 0) == 0) t = Base64::decode(t.substr(7));
            info.title = t;
        }
        if (headers.count("announce")) info.announce = headers["announce"];
        if (headers.count("profile-update-interval")) {
            try { info.update_interval_hours = std::stoi(headers["profile-update-interval"]); } catch (...) {}
        }
        if (headers.count("subscription-userinfo")) {
            std::istringstream iss(headers["subscription-userinfo"]);
            std::string token;
            while (std::getline(iss, token, ';')) {
                auto eq = token.find('=');
                if (eq == std::string::npos) continue;
                std::string k = token.substr(0, eq);
                auto s = k.find_first_not_of(" ");
                if (s != std::string::npos) k = k.substr(s);
                try {
                    long long v = std::stoll(token.substr(eq + 1));
                    if (k == "upload") info.upload = v;
                    else if (k == "download") info.download = v;
                    else if (k == "total") info.total = v;
                    else if (k == "expire") info.expire = v;
                } catch (...) {}
            }
        }

        std::string payload = body;
        if (body.find("://") == std::string::npos) {
            payload = Base64::decode(body);
        }

        std::istringstream lines(payload);
        std::string line;
        while (std::getline(lines, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            info.server_links.push_back(line);
            NodeConfig node = parseLink(line);
            if (node.protocol != ProtocolType::Unknown && !node.server.empty()) {
                info.nodes.push_back(node);
            }
        }

        return info;
    }
};
