#pragma once
#include <string>
#include <fstream>
#include <nlohmann/json.hpp>
#include "subscription.hpp"

class ConfigGenerator {
public:
    static bool writeSingBoxConfig(
        const std::string& outPath,
        const NodeConfig& node,
        bool tunMode,
        int proxyPort = 10808
    ) {
        using json = nlohmann::json;
        json cfg;

        cfg["log"] = {
            {"level", "info"},
            {"timestamp", true}
        };

        cfg["dns"] = {
            {"servers", json::array({
                {{"tag", "dns-remote"}, {"address", "https://1.1.1.1/dns-query"}, {"detour", "proxy"}},
                {{"tag", "dns-direct"}, {"address", "https://77.88.8.8/dns-query"}, {"detour", "direct"}}
            })},
            {"final", "dns-remote"}
        };

        json inbounds = json::array();
        if (tunMode) {
            inbounds.push_back({
                {"type", "tun"},
                {"tag", "tun-in"},
                {"interface_name", "LightTun0"},
                {"address", json::array({"172.19.0.1/30"})},
                {"mtu", 1400},
                {"auto_route", true},
                {"strict_route", true},
                {"stack", "mixed"}
            });
        } else {
            inbounds.push_back({
                {"type", "mixed"},
                {"tag", "mixed-in"},
                {"listen", "127.0.0.1"},
                {"listen_port", proxyPort}
            });
        }
        cfg["inbounds"] = inbounds;

        json outbound;
        outbound["tag"] = "proxy";
        outbound["server"] = node.server;
        outbound["server_port"] = node.port;

        if (node.protocol == ProtocolType::VLESS) {
            outbound["type"] = "vless";
            outbound["uuid"] = node.uuid_or_pass;
            outbound["packet_encoding"] = "xudp";
        } else if (node.protocol == ProtocolType::Trojan) {
            outbound["type"] = "trojan";
            outbound["password"] = node.uuid_or_pass;
        } else if (node.protocol == ProtocolType::Shadowsocks) {
            outbound["type"] = "shadowsocks";
            outbound["method"] = node.method;
            outbound["password"] = node.uuid_or_pass;
        } else if (node.protocol == ProtocolType::VMess) {
            outbound["type"] = "vmess";
            outbound["uuid"] = node.uuid_or_pass;
            outbound["alter_id"] = node.alter_id;
            outbound["security"] = node.method;
        } else {
            return false;
        }

        if (node.security == "tls" || node.security == "reality") {
            json tls = {
                {"enabled", true},
                {"server_name", node.sni.empty() ? node.server : node.sni}
            };
            if (!node.fp.empty()) {
                tls["utls"] = {{"enabled", true}, {"fingerprint", node.fp}};
            }
            if (node.security == "reality") {
                tls["reality"] = {
                    {"enabled", true},
                    {"public_key", node.pbk},
                    {"short_id", node.sid}
                };
            }
            outbound["tls"] = tls;
        }

        if (node.network == "ws" || node.network == "httpupgrade") {
            json tr = {
                {"type", node.network},
                {"path", node.path.empty() ? "/" : node.path}
            };
            if (!node.host.empty()) {
                tr["headers"] = {{"Host", node.host}};
            }
            outbound["transport"] = tr;
        }

        cfg["outbounds"] = json::array({
            outbound,
            {{"type", "direct"}, {"tag", "direct"}}
        });

        cfg["route"] = {
            {"auto_detect_interface", true},
            {"final", "proxy"}
        };

        std::ofstream f(outPath);
        if (!f.is_open()) return false;
        f << cfg.dump(2);
        return true;
    }
};
