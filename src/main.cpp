#include <string>
#include <vector>
#include <mutex>
#include <thread>
#include <atomic>
#include <chrono>
#include <ctime>
#include <cstring>
#include <cstdio>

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

struct AppState {
    AppSettings settings;
    SubscriptionInfo sub;
    std::mutex mtx;

    char urlBuf[2048]{};
    std::atomic<bool> fetching{false};
    std::atomic<bool> connected{false};
    std::atomic<bool> exiting{false};
    std::string status = "Отключено";

    CoreRunner runner;
    const int proxyPort = 10808;
    const std::string cfgPath = "lighttun_config.json";
};

static void setStatus(AppState& state, const std::string& s) {
    std::lock_guard<std::mutex> lock(state.mtx);
    state.status = s;
}

static void fetchSubscriptionAsync(AppState& state, const std::string& url) {
    if (url.empty() || state.fetching.exchange(true)) return;
    setStatus(state, "Обновление подписки...");

    std::thread([&state, url]() {
        SubscriptionInfo fetched = SubscriptionClient::fetch(url);
        {
            std::lock_guard<std::mutex> lock(state.mtx);
            if (!fetched.nodes.empty()) {
                state.sub = std::move(fetched);
                state.settings.sub_url = url;
                state.settings.update_interval_hours = state.sub.update_interval_hours;
                state.settings.last_updated = static_cast<long long>(std::time(nullptr));
                if (state.settings.selected_node < 0 ||
                    state.settings.selected_node >= static_cast<int>(state.sub.nodes.size())) {
                    state.settings.selected_node = 0;
                }
                state.settings.save();
                state.status = state.connected.load()
                    ? "Подключено (подписка обновлена)"
                    : "Готово (" + std::to_string(state.sub.nodes.size()) + " серв.)";
            } else {
                state.status = "Ошибка загрузки подписки";
            }
        }
        state.fetching.store(false);
    }).detach();
}

static void disconnect(AppState& state) {
    state.runner.stop();
    bool tunMode = false;
    {
        std::lock_guard<std::mutex> lock(state.mtx);
        tunMode = state.settings.tun_mode;
    }
    if (!tunMode) {
        ProxyManager::setSystemProxy(false);
    }
    state.connected.store(false);
    setStatus(state, "Отключено");
}

static bool connect(AppState& state) {
    NodeConfig node;
    bool tunMode = false;
    {
        std::lock_guard<std::mutex> lock(state.mtx);
        if (state.sub.nodes.empty()) {
            state.status = "Нет серверов в подписке";
            return false;
        }
        int idx = state.settings.selected_node;
        if (idx < 0 || idx >= static_cast<int>(state.sub.nodes.size())) idx = 0;
        node = state.sub.nodes[idx];
        tunMode = state.settings.tun_mode;
        state.settings.save();
    }

    if (tunMode && !PrivilegeManager::isElevated()) {
        if (PrivilegeManager::relaunchElevated("--tun")) {
            state.exiting.store(true);
            return false;
        }
        setStatus(state, "Для TUN нужны права администратора/root");
        return false;
    }

    if (!ConfigGenerator::writeSingBoxConfig(state.cfgPath, node, tunMode, state.proxyPort)) {
        setStatus(state, "Ошибка генерации конфига");
        return false;
    }

    std::string corePath = CoreRunner::findSingBox();
    if (corePath.empty()) {
        setStatus(state, "Не найден sing-box рядом с LightTun");
        return false;
    }

    if (!tunMode) {
        ProxyManager::setSystemProxy(true, "127.0.0.1", state.proxyPort);
    }

    if (!state.runner.start(corePath, state.cfgPath)) {
        if (!tunMode) ProxyManager::setSystemProxy(false);
        setStatus(state, "Не удалось запустить ядро");
        return false;
    }

    state.connected.store(true);
    setStatus(state, std::string("Подключено (") + (tunMode ? "TUN" : "System Proxy") + ")");
    return true;
}

int main(int argc, char* argv[]) {
    AppState state;
    state.settings = AppSettings::load();

    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--tun") {
            state.settings.tun_mode = true;
        }
    }

    std::strncpy(state.urlBuf, state.settings.sub_url.c_str(), sizeof(state.urlBuf) - 1);

    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);

    GLFWwindow* window = glfwCreateWindow(460, 390, "LightTun", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 130");

    if (!state.settings.sub_url.empty()) {
        fetchSubscriptionAsync(state, state.settings.sub_url);
    }

    std::thread autoUpdater([&state]() {
        while (!state.exiting.load()) {
            std::this_thread::sleep_for(std::chrono::seconds(30));
            if (state.exiting.load()) break;
            bool shouldUpdate = false;
            std::string url;
            {
                std::lock_guard<std::mutex> lock(state.mtx);
                if (state.settings.needsUpdate()) {
                    shouldUpdate = true;
                    url = state.settings.sub_url;
                }
            }
            if (shouldUpdate) {
                fetchSubscriptionAsync(state, url);
            }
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

        ImGui::Text("URL подписки");
        ImGui::SetNextItemWidth(-95.0f);
        ImGui::InputText("##url", state.urlBuf, sizeof(state.urlBuf));
        ImGui::SameLine();
        if (ImGui::Button("Обновить", ImVec2(-1, 0)) && !state.fetching.load()) {
            fetchSubscriptionAsync(state, std::string(state.urlBuf));
        }

        ImGui::Separator();

        bool toggleClicked = false;
        bool isConn = state.connected.load();

        {
            std::lock_guard<std::mutex> lock(state.mtx);

            if (!state.sub.title.empty()) {
                ImGui::Text("Профиль: %s", state.sub.title.c_str());
            }
            if (!state.sub.announce.empty()) {
                ImGui::TextWrapped("Сообщение: %s", state.sub.announce.c_str());
            }
            if (state.sub.total > 0) {
                double usedGb = (state.sub.upload + state.sub.download) / (1024.0 * 1024.0 * 1024.0);
                double totalGb = state.sub.total / (1024.0 * 1024.0 * 1024.0);
                ImGui::Text("Трафик: %.2f / %.2f ГБ", usedGb, totalGb);
            }

            ImGui::Spacing();
            ImGui::Text("Сервер");
            ImGui::SetNextItemWidth(-1);

            if (state.settings.selected_node < 0 ||
                state.settings.selected_node >= static_cast<int>(state.sub.nodes.size())) {
                state.settings.selected_node = 0;
            }

            const char* preview = state.sub.nodes.empty()
                ? "Нет серверов"
                : state.sub.nodes[state.settings.selected_node].tag.c_str();

            if (ImGui::BeginCombo("##server", preview)) {
                for (int i = 0; i < static_cast<int>(state.sub.nodes.size()); ++i) {
                    bool isSelected = (state.settings.selected_node == i);
                    if (ImGui::Selectable(state.sub.nodes[i].tag.c_str(), isSelected)) {
                        state.settings.selected_node = i;
                        state.settings.save();
                    }
                    if (isSelected) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }

            ImGui::Spacing();
            ImGui::Text("Режим подключения");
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

            if (ImGui::Checkbox("Автообновление подписки", &state.settings.auto_update)) {
                state.settings.save();
            }
            ImGui::SameLine();
            ImGui::TextDisabled("(%d ч.)", state.settings.update_interval_hours);

            ImGui::Spacing();
            toggleClicked = ImGui::Button(isConn ? "Отключиться" : "Подключиться", ImVec2(-1, 46));
            ImGui::Spacing();
            ImGui::Text("Статус: %s", state.status.c_str());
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
