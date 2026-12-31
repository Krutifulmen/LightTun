#include <string>
#include <vector>
#include <mutex>
#include <thread>
#include <atomic>
#include <chrono>
#include <ctime>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <filesystem>

#include <GLFW/glfw3.h>
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include "subscription.hpp"
#include "proxy_manager.hpp"
#include "privilege.hpp"
#include "config_gen.hpp"
#include "core_runner.hpp"
#include "settings.hpp"
#include "updater.hpp"

#ifdef _WIN32
#include <shellapi.h>
#endif

static constexpr const char* APP_VERSION = "1.0.0";

struct Loc {
    const char* saved_subs;
    const char* del;
    const char* name;
    const char* sub_url;
    const char* save;
    const char* refresh;
    const char* announce;
    const char* traffic;
    const char* server;
    const char* no_servers;
    const char* mode;
    const char* auto_upd;
    const char* connect;
    const char* disconnect;
    const char* status;
    const char* disconnected;
    const char* settings_tab;
    const char* main_tab;
    const char* core;
    const char* language;
    const char* proxy_port;
    const char* show_details;
    const char* check_updates;
    const char* update_avail;
    const char* up_to_date;
    const char* open_release;
    const char* no_wintun;
    const char* xray_tun_note;
};

static Loc getLoc(const std::string& lang) {
    if (lang == "ru") {
        return {
            "Сохранённые подписки", "Удалить", "Название", "URL подписки", "Сохранить", "Обновить",
            "Сообщение", "Трафик", "Сервер", "Нет серверов", "Режим подключения", "Автообновление",
            "Подключиться", "Отключиться", "Статус", "Отключено", "Настройки", "Главное",
            "Ядро", "Язык", "Порт прокси", "Показывать параметры сервера", "Проверить обновления",
            "Доступно обновление", "Актуальная версия", "Открыть релиз",
            "Не найден wintun.dll рядом с LightTun.exe",
            "Для Xray используется System Proxy; для TUN выберите sing-box"
        };
    }
    return {
        "Saved subscriptions", "Delete", "Name", "Subscription URL", "Save", "Refresh",
        "Announce", "Traffic", "Server", "No servers", "Connection mode", "Auto-update",
        "Connect", "Disconnect", "Status", "Disconnected", "Settings", "Main",
        "Core", "Language", "Proxy port", "Show server config details", "Check for updates",
        "Update available", "Up to date", "Open release",
        "wintun.dll not found next to LightTun.exe",
        "Xray uses System Proxy; switch to sing-box for TUN"
    };
}

static void openUrl(const std::string& url) {
#ifdef _WIN32
    ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
    std::string cmd = "xdg-open \"" + url + "\" >/dev/null 2>&1 &";
    int rc = std::system(cmd.c_str());
    (void)rc;
#endif
}

struct AppState {
    AppSettings settings;
    std::vector<NodeConfig> nodes;
    UpdateInfo updateInfo;
    std::mutex mtx;

    char urlBuf[2048]{};
    char nameBuf[256]{};
    int portBuf = 10808;
    int activeTab = 0; // 0 = Main, 1 = Settings

    std::atomic<bool> fetching{false};
    std::atomic<bool> checkingUpdate{false};
    std::atomic<bool> connected{false};
    std::atomic<bool> exiting{false};
    std::string status = "Disconnected";

    CoreRunner runner;
    const std::string cfgPath = "lighttun_config.json";
};

static void setStatus(AppState& state, const std::string& s) {
    std::lock_guard<std::mutex> lock(state.mtx);
    state.status = s;
}

static void rebuildNodesFromCache(AppState& state) {
    state.nodes.clear();
    SavedSubscription* cur = state.settings.current();
    if (!cur) return;
    for (const auto& link : cur->raw_links) {
        NodeConfig node = SubscriptionClient::parseLink(link);
        if (node.protocol != ProtocolType::Unknown && !node.server.empty()) {
            state.nodes.push_back(std::move(node));
        }
    }
    if (cur->selected_node < 0 || cur->selected_node >= static_cast<int>(state.nodes.size())) {
        cur->selected_node = 0;
    }
}

static void loadCyrillicFont(ImGuiIO& io) {
    namespace fs = std::filesystem;
#ifdef _WIN32
    const char* candidates[] = {
        "C:\\Windows\\Fonts\\segoeui.ttf",
        "C:\\Windows\\Fonts\\arial.ttf",
        "C:\\Windows\\Fonts\\tahoma.ttf"
    };
#else
    const char* candidates[] = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf"
    };
#endif
    for (const char* path : candidates) {
        if (fs::exists(path)) {
            ImFontConfig cfg;
            cfg.OversampleH = 2;
            cfg.OversampleV = 1;
            if (io.Fonts->AddFontFromFileTTF(path, 16.0f, &cfg, io.Fonts->GetGlyphRangesCyrillic())) {
                return;
            }
        }
    }
}

static void checkUpdateAsync(AppState& state) {
    if (state.checkingUpdate.exchange(true)) return;
    std::thread([&state]() {
        UpdateInfo info = UpdateChecker::check(APP_VERSION);
        {
            std::lock_guard<std::mutex> lock(state.mtx);
            if (info.checked) state.updateInfo = info;
        }
        state.checkingUpdate.store(false);
    }).detach();
}

static void fetchSubscriptionAsync(AppState& state, const std::string& url, const std::string& customName, int targetIdx = -1) {
    if (url.empty() || state.fetching.exchange(true)) return;
    setStatus(state, "Updating...");

    std::thread([&state, url, customName, targetIdx]() {
        SubscriptionInfo fetched = SubscriptionClient::fetch(url);
        {
            std::lock_guard<std::mutex> lock(state.mtx);
            if (!fetched.nodes.empty()) {
                int idx = targetIdx;
                if (idx < 0 || idx >= static_cast<int>(state.settings.subscriptions.size())) {
                    std::string title = !customName.empty() ? customName : fetched.title;
                    idx = state.settings.upsertSubscription(url, title);
                } else {
                    state.settings.subscriptions[idx].url = url;
                    if (!customName.empty()) {
                        state.settings.subscriptions[idx].name = customName;
                    } else if (!fetched.title.empty() && state.settings.subscriptions[idx].name.empty()) {
                        state.settings.subscriptions[idx].name = fetched.title;
                    }
                    state.settings.active_sub = idx;
                }

                SavedSubscription& sub = state.settings.subscriptions[idx];
                sub.raw_links = fetched.server_links;
                sub.announce = fetched.announce;
                sub.upload = fetched.upload;
                sub.download = fetched.download;
                sub.total = fetched.total;
                sub.expire = fetched.expire;
                sub.update_interval_hours = (std::max)(1, fetched.update_interval_hours);
                sub.last_updated = static_cast<long long>(std::time(nullptr));

                rebuildNodesFromCache(state);
                state.settings.save();

                std::strncpy(state.urlBuf, sub.url.c_str(), sizeof(state.urlBuf) - 1);
                state.urlBuf[sizeof(state.urlBuf) - 1] = '\0';
                std::strncpy(state.nameBuf, sub.name.c_str(), sizeof(state.nameBuf) - 1);
                state.nameBuf[sizeof(state.nameBuf) - 1] = '\0';

                state.status = "OK (" + std::to_string(state.nodes.size()) + ")";
            } else {
                state.status = "Fetch failed";
            }
        }
        state.fetching.store(false);
    }).detach();
}

static void disconnect(AppState& state) {
    state.runner.stop();
    bool tunMode = false;
    std::string lang = "en";
    {
        std::lock_guard<std::mutex> lock(state.mtx);
        tunMode = state.settings.tun_mode;
        lang = state.settings.language;
    }
    if (!tunMode) {
        ProxyManager::setSystemProxy(false);
    }
    state.connected.store(false);
    setStatus(state, getLoc(lang).disconnected);
}

static bool connect(AppState& state) {
    NodeConfig node;
    bool tunMode = false;
    int proxyPort = 10808;
    CoreEngine engine = CoreEngine::SingBox;
    std::string lang = "en";

    {
        std::lock_guard<std::mutex> lock(state.mtx);
        lang = state.settings.language;
        Loc loc = getLoc(lang);
        SavedSubscription* cur = state.settings.current();
        if (!cur || state.nodes.empty()) {
            state.status = loc.no_servers;
            return false;
        }
        int idx = std::clamp(cur->selected_node, 0, static_cast<int>(state.nodes.size()) - 1);
        node = state.nodes[idx];
        tunMode = state.settings.tun_mode;
        proxyPort = state.settings.proxy_port;
        engine = state.settings.core_engine;
        state.settings.save();
    }

    Loc loc = getLoc(lang);

    if (tunMode && engine == CoreEngine::Xray) {
        setStatus(state, loc.xray_tun_note);
        return false;
    }

    if (tunMode && !CoreRunner::hasWintun()) {
        setStatus(state, loc.no_wintun);
        return false;
    }

    if (tunMode && !PrivilegeManager::isElevated()) {
        if (PrivilegeManager::relaunchElevated("--tun")) {
            state.exiting.store(true);
            return false;
        }
        setStatus(state, "Admin / root required for TUN");
        return false;
    }

    bool cfgOk = (engine == CoreEngine::Xray)
        ? ConfigGenerator::writeXrayConfig(state.cfgPath, node, proxyPort)
        : ConfigGenerator::writeSingBoxConfig(state.cfgPath, node, tunMode, proxyPort);

    if (!cfgOk) {
        setStatus(state, "Config error");
        return false;
    }

    std::string corePath = CoreRunner::findCore(engine);
    if (corePath.empty()) {
        setStatus(state, engine == CoreEngine::Xray ? "xray not found" : "sing-box not found");
        return false;
    }

    if (!tunMode) {
        ProxyManager::setSystemProxy(true, "127.0.0.1", proxyPort);
    }

    if (!state.runner.start(engine, corePath, state.cfgPath)) {
        if (!tunMode) ProxyManager::setSystemProxy(false);
        setStatus(state, "Failed to start core");
        return false;
    }

    state.connected.store(true);
    setStatus(state, std::string(engine == CoreEngine::Xray ? "Xray" : "sing-box") + (tunMode ? " [TUN]" : " [Proxy]"));
    return true;
}

int main(int argc, char* argv[]) {
    AppState state;
    state.settings = AppSettings::load();
    state.portBuf = state.settings.proxy_port;
    state.updateInfo.current_version = APP_VERSION;

    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--tun") state.settings.tun_mode = true;
    }

    if (SavedSubscription* cur = state.settings.current()) {
        std::strncpy(state.urlBuf, cur->url.c_str(), sizeof(state.urlBuf) - 1);
        std::strncpy(state.nameBuf, cur->name.c_str(), sizeof(state.nameBuf) - 1);
        rebuildNodesFromCache(state);
    }

    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);

    GLFWwindow* window = glfwCreateWindow(540, 500, "LightTun v1.0.0", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGuiIO& io = ImGui::GetIO();
    loadCyrillicFont(io);

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 130");

    if (state.settings.check_updates_on_start) {
        checkUpdateAsync(state);
    }

    {
        std::lock_guard<std::mutex> lock(state.mtx);
        int idx = state.settings.active_sub;
        if (state.settings.needsUpdate(idx)) {
            const auto& sub = state.settings.subscriptions[idx];
            fetchSubscriptionAsync(state, sub.url, sub.name, idx);
        }
    }

    std::thread autoUpdater([&state]() {
        while (!state.exiting.load()) {
            std::this_thread::sleep_for(std::chrono::seconds(30));
            if (state.exiting.load()) break;
            bool shouldUpdate = false;
            int idx = -1;
            std::string url, name;
            {
                std::lock_guard<std::mutex> lock(state.mtx);
                idx = state.settings.active_sub;
                if (state.settings.needsUpdate(idx)) {
                    shouldUpdate = true;
                    url = state.settings.subscriptions[idx].url;
                    name = state.settings.subscriptions[idx].name;
                }
            }
            if (shouldUpdate) fetchSubscriptionAsync(state, url, name, idx);
        }
    });

    while (!glfwWindowShouldClose(window) && !state.exiting.load()) {
        glfwPollEvents();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("LightTunMain", nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);

        bool toggleClicked = false;
        bool isConn = state.connected.load();

        {
            std::lock_guard<std::mutex> lock(state.mtx);
            Loc loc = getLoc(state.settings.language);

            if (state.updateInfo.has_update) {
                ImGui::TextColored(ImVec4(0.35f, 0.9f, 0.5f, 1.0f), "%s: v%s -> v%s",
                    loc.update_avail, state.updateInfo.current_version.c_str(), state.updateInfo.latest_version.c_str());
                ImGui::SameLine();
                if (ImGui::SmallButton(loc.open_release)) {
                    openUrl(state.updateInfo.html_url);
                }
                ImGui::Separator();
            }

            if (ImGui::BeginTabBar("Tabs")) {
                if (ImGui::BeginTabItem(loc.main_tab)) {
                    state.activeTab = 0;

                    ImGui::Text("%s", loc.saved_subs);
                    ImGui::SetNextItemWidth(-120.0f);
                    const char* subPreview = state.settings.subscriptions.empty()
                        ? loc.no_servers
                        : state.settings.subscriptions[state.settings.active_sub].name.c_str();
                    if (ImGui::BeginCombo("##saved_subs", subPreview)) {
                        for (int i = 0; i < static_cast<int>(state.settings.subscriptions.size()); ++i) {
                            const auto& s = state.settings.subscriptions[i];
                            bool sel = (state.settings.active_sub == i);
                            if (ImGui::Selectable(s.name.c_str(), sel)) {
                                state.settings.active_sub = i;
                                std::strncpy(state.urlBuf, s.url.c_str(), sizeof(state.urlBuf) - 1);
                                std::strncpy(state.nameBuf, s.name.c_str(), sizeof(state.nameBuf) - 1);
                                rebuildNodesFromCache(state);
                                state.settings.save();
                            }
                            if (sel) ImGui::SetItemDefaultFocus();
                        }
                        ImGui::EndCombo();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(loc.del, ImVec2(-1, 0)) && !state.settings.subscriptions.empty()) {
                        int idx = state.settings.active_sub;
                        state.settings.subscriptions.erase(state.settings.subscriptions.begin() + idx);
                        state.nodes.clear();
                        if (!state.settings.subscriptions.empty()) {
                            state.settings.active_sub = std::clamp(idx, 0, static_cast<int>(state.settings.subscriptions.size()) - 1);
                            const auto& s = state.settings.subscriptions[state.settings.active_sub];
                            std::strncpy(state.urlBuf, s.url.c_str(), sizeof(state.urlBuf) - 1);
                            std::strncpy(state.nameBuf, s.name.c_str(), sizeof(state.nameBuf) - 1);
                            rebuildNodesFromCache(state);
                        } else {
                            state.settings.active_sub = 0;
                            state.urlBuf[0] = '\0';
                            state.nameBuf[0] = '\0';
                        }
                        state.settings.save();
                    }

                    ImGui::Text("%s", loc.name);
                    ImGui::SetNextItemWidth(-1);
                    ImGui::InputText("##sub_name", state.nameBuf, sizeof(state.nameBuf));

                    ImGui::Text("%s", loc.sub_url);
                    ImGui::SetNextItemWidth(-190.0f);
                    ImGui::InputText("##url", state.urlBuf, sizeof(state.urlBuf));
                    ImGui::SameLine();
                    if (ImGui::Button(loc.save, ImVec2(90, 0)) && state.urlBuf[0] != '\0') {
                        int idx = state.settings.upsertSubscription(state.urlBuf, state.nameBuf);
                        state.settings.save();
                        state.status = state.settings.subscriptions[idx].name;
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(loc.refresh, ImVec2(-1, 0)) && !state.fetching.load()) {
                        std::string url(state.urlBuf), name(state.nameBuf);
                        int idx = state.settings.active_sub;
                        if (idx >= 0 && idx < static_cast<int>(state.settings.subscriptions.size()) &&
                            state.settings.subscriptions[idx].url != url) {
                            idx = -1;
                        }
                        fetchSubscriptionAsync(state, url, name, idx);
                    }

                    SavedSubscription* cur = state.settings.current();
                    if (cur && !cur->announce.empty()) {
                        ImGui::TextWrapped("%s: %s", loc.announce, cur->announce.c_str());
                    }
                    if (cur && cur->total > 0) {
                        double used = (cur->upload + cur->download) / (1024.0 * 1024.0 * 1024.0);
                        double tot = cur->total / (1024.0 * 1024.0 * 1024.0);
                        ImGui::Text("%s: %.2f / %.2f GB", loc.traffic, used, tot);
                    }

                    ImGui::Spacing();
                    ImGui::Text("%s", loc.server);
                    ImGui::SetNextItemWidth(-1);

                    int selNode = cur ? std::clamp(cur->selected_node, 0, (std::max)(0, static_cast<int>(state.nodes.size()) - 1)) : 0;
                    std::string previewStr = state.nodes.empty()
                        ? loc.no_servers
                        : ConfigGenerator::formatNodeLabel(state.nodes[selNode], state.settings.show_node_details);

                    if (ImGui::BeginCombo("##server", previewStr.c_str())) {
                        for (int i = 0; i < static_cast<int>(state.nodes.size()); ++i) {
                            std::string itemLabel = ConfigGenerator::formatNodeLabel(state.nodes[i], state.settings.show_node_details);
                            bool sel = (selNode == i);
                            if (ImGui::Selectable(itemLabel.c_str(), sel)) {
                                if (cur) {
                                    cur->selected_node = i;
                                    state.settings.save();
                                }
                            }
                            if (sel) ImGui::SetItemDefaultFocus();
                        }
                        ImGui::EndCombo();
                    }

                    ImGui::Spacing();
                    ImGui::Text("%s", loc.mode);
                    int mode = state.settings.tun_mode ? 1 : 0;
                    if (ImGui::RadioButton("System Proxy", &mode, 0)) {
                        state.settings.tun_mode = false;
                        state.settings.save();
                    }
                    ImGui::SameLine();
                    if (ImGui::RadioButton("TUN", &mode, 1)) {
                        state.settings.tun_mode = true;
                        state.settings.save();
                    }

                    if (ImGui::Checkbox(loc.auto_upd, &state.settings.auto_update)) {
                        state.settings.save();
                    }

                    ImGui::Spacing();
                    toggleClicked = ImGui::Button(isConn ? loc.disconnect : loc.connect, ImVec2(-1, 46));
                    ImGui::Spacing();
                    ImGui::TextWrapped("%s: %s", loc.status, state.status.c_str());

                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem(loc.settings_tab)) {
                    state.activeTab = 1;

                    ImGui::Text("%s", loc.core);
                    int coreIdx = (state.settings.core_engine == CoreEngine::Xray) ? 1 : 0;
                    if (ImGui::RadioButton("sing-box", &coreIdx, 0)) {
                        state.settings.core_engine = CoreEngine::SingBox;
                        state.settings.save();
                    }
                    ImGui::SameLine();
                    if (ImGui::RadioButton("xray", &coreIdx, 1)) {
                        state.settings.core_engine = CoreEngine::Xray;
                        state.settings.tun_mode = false;
                        state.settings.save();
                    }

                    ImGui::Spacing();
                    ImGui::Text("%s", loc.language);
                    int langIdx = (state.settings.language == "ru") ? 1 : 0;
                    if (ImGui::RadioButton("English", &langIdx, 0)) {
                        state.settings.language = "en";
                        state.settings.save();
                    }
                    ImGui::SameLine();
                    if (ImGui::RadioButton("Русский", &langIdx, 1)) {
                        state.settings.language = "ru";
                        state.settings.save();
                    }

                    ImGui::Spacing();
                    ImGui::SetNextItemWidth(160);
                    if (ImGui::InputInt(loc.proxy_port, &state.portBuf)) {
                        state.settings.proxy_port = std::clamp(state.portBuf, 1024, 65535);
                        state.settings.save();
                    }

                    if (ImGui::Checkbox(loc.show_details, &state.settings.show_node_details)) {
                        state.settings.save();
                    }
                    if (ImGui::Checkbox(loc.auto_upd, &state.settings.auto_update)) {
                        state.settings.save();
                    }

                    ImGui::Spacing();
                    if (ImGui::Button(loc.check_updates) && !state.checkingUpdate.load()) {
                        checkUpdateAsync(state);
                    }
                    ImGui::SameLine();
                    if (state.updateInfo.has_update) {
                        ImGui::TextColored(ImVec4(0.35f, 0.9f, 0.5f, 1.0f), "%s: v%s",
                            loc.update_avail, state.updateInfo.latest_version.c_str());
                    } else {
                        ImGui::TextDisabled("%s (v%s)", loc.up_to_date, APP_VERSION);
                    }

                    ImGui::EndTabItem();
                }

                ImGui::EndTabBar();
            }
        }

        ImGui::End();

        if (toggleClicked) {
            if (isConn) disconnect(state);
            else connect(state);
        }

        ImGui::Render();
        int display_w, display_h;
        glfwGetFramebufferSize(window, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        glClearColor(0.10f, 0.11f, 0.13f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    state.exiting.store(true);
    if (autoUpdater.joinable()) autoUpdater.join();
    if (state.connected.load()) disconnect(state);

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
