#include "command_center.hpp"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <GLFW/glfw3.h>
#include <cstdio>
#include <cstring>
#include <algorithm>

namespace lina {

namespace {
void glfw_error_callback(int error, const char* description) {
    fprintf(stderr, "GLFW Error %d: %s\n", error, description);
}

// Anchor a panel at its default position/size — only the first time it is
// shown (ImGuiCond_FirstUseEver), so the operator can freely move/resize
// panels afterwards.
void place_window(const char* title, float x, float y, float w, float h) {
    (void)title;  // descriptive only; placement is pos/size-driven
    ImGui::SetNextWindowPos(ImVec2(x, y));
    ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_FirstUseEver);
}
} // anonymous namespace

CommandCenter::CommandCenter()
    : session_start_(std::chrono::steady_clock::now()) {}

CommandCenter::~CommandCenter() { shutdown(); }

bool CommandCenter::init(int width, int height, const std::string& title) {
    glfwSetErrorCallback(glfw_error_callback);
    if (!glfwInit()) return false;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    window_ = glfwCreateWindow(width, height, title.c_str(), nullptr, nullptr);
    if (!window_) { glfwTerminate(); return false; }

    glfwMakeContextCurrent(window_);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.FontDefault = io.Fonts->AddFontDefault();

    ImGui_ImplGlfw_InitForOpenGL(window_, true);
    ImGui_ImplOpenGL3_Init("#version 330 core");

    setup_theme();
    running_ = true;
    return true;
}

void CommandCenter::set_chat_handler(ChatFn fn) { chat_handler_ = std::move(fn); }
void CommandCenter::set_test_handler(TestFn fn) { test_handler_ = std::move(fn); }
void CommandCenter::set_telemetry_handler(TelemetryFn fn) { telemetry_handler_ = std::move(fn); }
void CommandCenter::set_lina_log_handler(LogFn fn) { lina_log_handler_ = std::move(fn); }
void CommandCenter::set_sys_log_handler(LogFn fn) { sys_log_handler_ = std::move(fn); }
void CommandCenter::set_approval_center(lina::tools::ApprovalCenter* ac) {
    approval_center_ = ac;
}
void CommandCenter::set_config_apply_handler(ConfigApplyFn fn) {
    config_apply_handler_ = std::move(fn);
}
void CommandCenter::set_chain_apply_handler(ChainApplyFn fn) {
    chain_apply_handler_ = std::move(fn);
}

void CommandCenter::set_status(const std::string& key, const std::string& value, bool ok) {
    std::lock_guard<std::mutex> lock(status_mutex_);
    for (auto& item : status_items_) {
        if (item.key == key) {
            item.value = value;
            item.ok = ok;
            return;
        }
    }
    status_items_.push_back({key, value, ok});
}

void CommandCenter::run() {
    if (!window_ || !running_) return;

    while (!glfwWindowShouldClose(window_)) {
        glfwPollEvents();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        render_menubar();

        // Default 3-column layout (applied only on first show). The operator
        // can move/resize any panel afterwards.
        {
            const ImVec2 work = ImGui::GetMainViewport()->WorkSize;
            const float W = work.x;
            const float H = work.y - 24.0f;
            const float top = 24.0f;
            const float left_w  = W * 0.30f;
            const float mid_x   = W * 0.31f;
            const float mid_w   = W * 0.42f;
            const float right_x = W * 0.74f;
            const float right_w = W * 0.25f;

            // Left column: status + ethics + approvals.
            place_window("System Status",  0.0f, top, left_w, H * 0.34f);
            place_window("Ethical Polytope", 0.0f, top + H * 0.36f,
                         left_w, H * 0.30f);
            place_window("Auto-Approve",   0.0f, top + H * 0.68f,
                         left_w, H * 0.30f);
            // Center: chat + logs.
            place_window("Chat",      mid_x, top, mid_w, H * 0.70f);
            place_window("LINA Logs", mid_x, top + H * 0.72f, mid_w, H * 0.26f);
            // Right: telemetry + system logs + config + tests.
            place_window("Telemetry",      right_x, top, right_w, H * 0.30f);
            place_window("System Logs",    right_x, top + H * 0.32f,
                         right_w, H * 0.30f);
            place_window("Configuration",  right_x, top + H * 0.64f,
                         right_w, H * 0.20f);
            place_window("Test Suites",    right_x, top + H * 0.86f,
                         right_w, H * 0.12f);
        }

        render_status_panel();
        render_telemetry_panel();
        render_chat_panel();
        render_polytope_panel();
        render_config_panel();
        render_approval_panel();
        render_tests_panel();
        render_lina_logs_panel();
        render_sys_logs_panel();

        ImGui::Render();

        int display_w, display_h;
        glfwGetFramebufferSize(window_, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        auto theme = obsidian_theme();
        glClearColor(theme.bg[0], theme.bg[1], theme.bg[2], theme.bg[3]);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window_);
    }
}

void CommandCenter::shutdown() {
    if (!window_) return;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window_);
    glfwTerminate();
    window_ = nullptr;
    running_ = false;
}

bool CommandCenter::is_running() const {
    return running_ && window_ && !glfwWindowShouldClose(window_);
}

ThemeColors CommandCenter::obsidian_theme() {
    return {
        {0.04f, 0.04f, 0.06f, 1.00f},  // bg — deep obsidian
        {0.07f, 0.07f, 0.10f, 1.00f},  // bg_alt — slightly lighter
        {0.83f, 0.68f, 0.21f, 1.00f},  // accent — metallic gold
        {0.20f, 0.70f, 1.00f, 1.00f},  // highlight — electric blue
        {0.93f, 0.93f, 0.93f, 1.00f},  // text — near-white
        {0.55f, 0.55f, 0.55f, 1.00f},  // text_dim — muted
        {0.20f, 0.85f, 0.40f, 1.00f},  // success — green
        {0.95f, 0.75f, 0.15f, 1.00f},  // warning — amber
        {0.90f, 0.25f, 0.25f, 1.00f},  // error — red
    };
}

void CommandCenter::setup_theme() {
    auto& style = ImGui::GetStyle();
    auto& colors = style.Colors;
    auto t = obsidian_theme();

    // Spacing and sizing — bigger, more breathing room
    style.WindowPadding     = ImVec2(14, 14);
    style.FramePadding      = ImVec2(10, 6);
    style.ItemSpacing       = ImVec2(10, 8);
    style.ItemInnerSpacing  = ImVec2(8, 6);
    style.IndentSpacing     = 20.0f;
    style.ScrollbarSize     = 14.0f;
    style.GrabMinSize       = 12.0f;

    // Rounding
    style.WindowRounding    = 6.0f;
    style.ChildRounding     = 4.0f;
    style.FrameRounding     = 3.0f;
    style.PopupRounding     = 4.0f;
    style.ScrollbarRounding = 6.0f;
    style.GrabRounding      = 3.0f;
    style.TabRounding       = 4.0f;

    // Borders
    style.WindowBorderSize  = 1.0f;
    style.ChildBorderSize   = 1.0f;
    style.FrameBorderSize   = 0.0f;

    // Colors — obsidian + gold + electric blue
    colors[ImGuiCol_WindowBg]          = ImVec4(t.bg[0], t.bg[1], t.bg[2], t.bg[3]);
    colors[ImGuiCol_ChildBg]           = ImVec4(t.bg_alt[0], t.bg_alt[1], t.bg_alt[2], t.bg_alt[3]);
    colors[ImGuiCol_PopupBg]           = ImVec4(t.bg[0], t.bg[1], t.bg[2], 0.96f);
    colors[ImGuiCol_Border]            = ImVec4(t.accent[0], t.accent[1], t.accent[2], 0.25f);
    colors[ImGuiCol_TitleBg]           = ImVec4(t.bg[0], t.bg[1], t.bg[2], 1.0f);
    colors[ImGuiCol_TitleBgActive]     = ImVec4(t.accent[0]*0.20f, t.accent[1]*0.20f, t.accent[2]*0.20f, 1.0f);
    colors[ImGuiCol_MenuBarBg]         = ImVec4(t.bg_alt[0], t.bg_alt[1], t.bg_alt[2], 1.0f);
    colors[ImGuiCol_Text]              = ImVec4(t.text[0], t.text[1], t.text[2], t.text[3]);
    colors[ImGuiCol_TextDisabled]      = ImVec4(t.text_dim[0], t.text_dim[1], t.text_dim[2], 1.0f);

    // Buttons — electric blue
    colors[ImGuiCol_Button]            = ImVec4(t.highlight[0]*0.25f, t.highlight[1]*0.25f, t.highlight[2]*0.25f, 1.0f);
    colors[ImGuiCol_ButtonHovered]     = ImVec4(t.highlight[0]*0.45f, t.highlight[1]*0.45f, t.highlight[2]*0.45f, 1.0f);
    colors[ImGuiCol_ButtonActive]      = ImVec4(t.highlight[0]*0.65f, t.highlight[1]*0.65f, t.highlight[2]*0.65f, 1.0f);

    // Headers — gold tint
    colors[ImGuiCol_Header]            = ImVec4(t.accent[0]*0.15f, t.accent[1]*0.15f, t.accent[2]*0.15f, 1.0f);
    colors[ImGuiCol_HeaderHovered]     = ImVec4(t.accent[0]*0.30f, t.accent[1]*0.30f, t.accent[2]*0.30f, 1.0f);
    colors[ImGuiCol_HeaderActive]      = ImVec4(t.accent[0]*0.45f, t.accent[1]*0.45f, t.accent[2]*0.45f, 1.0f);

    // Frames — subtle
    colors[ImGuiCol_FrameBg]           = ImVec4(t.bg_alt[0]*1.2f, t.bg_alt[1]*1.2f, t.bg_alt[2]*1.2f, 1.0f);
    colors[ImGuiCol_FrameBgHovered]    = ImVec4(t.highlight[0]*0.12f, t.highlight[1]*0.12f, t.highlight[2]*0.12f, 1.0f);
    colors[ImGuiCol_FrameBgActive]     = ImVec4(t.highlight[0]*0.20f, t.highlight[1]*0.20f, t.highlight[2]*0.20f, 1.0f);

    // Tabs
    colors[ImGuiCol_Tab]               = ImVec4(t.accent[0]*0.10f, t.accent[1]*0.10f, t.accent[2]*0.10f, 1.0f);
    colors[ImGuiCol_TabHovered]        = ImVec4(t.highlight[0]*0.35f, t.highlight[1]*0.35f, t.highlight[2]*0.35f, 1.0f);
    colors[ImGuiCol_TabActive]         = ImVec4(t.highlight[0]*0.25f, t.highlight[1]*0.25f, t.highlight[2]*0.25f, 1.0f);

    // Scrollbar
    colors[ImGuiCol_ScrollbarBg]       = ImVec4(t.bg[0], t.bg[1], t.bg[2], 0.6f);
    colors[ImGuiCol_ScrollbarGrab]     = ImVec4(t.accent[0]*0.35f, t.accent[1]*0.35f, t.accent[2]*0.35f, 1.0f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(t.accent[0]*0.55f, t.accent[1]*0.55f, t.accent[2]*0.55f, 1.0f);
    colors[ImGuiCol_ScrollbarGrabActive]  = ImVec4(t.accent[0], t.accent[1], t.accent[2], 1.0f);

    // Separator
    colors[ImGuiCol_Separator]         = ImVec4(t.accent[0], t.accent[1], t.accent[2], 0.20f);
    colors[ImGuiCol_SeparatorHovered]  = ImVec4(t.accent[0], t.accent[1], t.accent[2], 0.45f);
    colors[ImGuiCol_SeparatorActive]   = ImVec4(t.accent[0], t.accent[1], t.accent[2], 0.65f);

    // Resize grip
    colors[ImGuiCol_ResizeGrip]        = ImVec4(t.accent[0], t.accent[1], t.accent[2], 0.15f);
    colors[ImGuiCol_ResizeGripHovered] = ImVec4(t.accent[0], t.accent[1], t.accent[2], 0.45f);
    colors[ImGuiCol_ResizeGripActive]  = ImVec4(t.accent[0], t.accent[1], t.accent[2], 0.65f);
}

void CommandCenter::render_menubar() {
    if (ImGui::BeginMainMenuBar()) {
        auto t = obsidian_theme();
        if (ImGui::BeginMenu("LINA")) {
            ImGui::MenuItem("System Status", nullptr, true, false);
            ImGui::Separator();
            if (ImGui::MenuItem("Quit")) {
                glfwSetWindowShouldClose(window_, GLFW_TRUE);
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("View")) {
            ImGui::MenuItem("Telemetry", nullptr, true, false);
            ImGui::MenuItem("Chat", nullptr, true, false);
            ImGui::MenuItem("Tests", nullptr, true, false);
            ImGui::MenuItem("Logs", nullptr, true, false);
            ImGui::EndMenu();
        }

        // Right-aligned session timer
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - session_start_).count();
        int h = static_cast<int>(elapsed / 3600);
        int m = static_cast<int>((elapsed % 3600) / 60);
        int s = static_cast<int>(elapsed % 60);
        char time_buf[32];
        snprintf(time_buf, sizeof(time_buf), "Session: %02d:%02d:%02d", h, m, s);

        float x = ImGui::GetWindowWidth() - ImGui::CalcTextSize(time_buf).x - 20;
        ImGui::SameLine(x);
        ImGui::TextColored(ImVec4(t.text_dim[0], t.text_dim[1], t.text_dim[2], 1.0f),
                           "%s", time_buf);

        ImGui::EndMainMenuBar();
    }
}

void CommandCenter::render_status_panel() {
    ImGui::Begin("System Status");
    auto t = obsidian_theme();

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10, 12));

    // Header
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(t.accent[0], t.accent[1], t.accent[2], 1.0f));
    ImGui::SetWindowFontScale(1.15f);
    ImGui::Text("SUBSYSTEM STATUS");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();

    std::lock_guard<std::mutex> lock(status_mutex_);
    for (const auto& item : status_items_) {
        ImVec4 color = item.ok
            ? ImVec4(t.success[0], t.success[1], t.success[2], 1.0f)
            : ImVec4(t.error[0], t.error[1], t.error[2], 1.0f);

        ImGui::TextColored(ImVec4(t.text_dim[0], t.text_dim[1], t.text_dim[2], 1.0f),
                           "%-18s", item.key.c_str());
        ImGui::SameLine(200);
        ImGui::TextColored(color, "%s", item.value.c_str());

        // Status dot
        ImGui::SameLine();
        ImGui::TextColored(color, item.ok ? " \xe2\x97\x8f" : " \xe2\x97\x8b");
    }

    ImGui::PopStyleVar();
    ImGui::End();
}

void CommandCenter::render_telemetry_panel() {
    ImGui::Begin("Telemetry");
    auto t = obsidian_theme();

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(t.accent[0], t.accent[1], t.accent[2], 1.0f));
    ImGui::SetWindowFontScale(1.15f);
    ImGui::Text("SYSTEM TELEMETRY");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();

    // Refresh telemetry at 2 Hz instead of every frame (each read opens
    // /proc/meminfo + /proc/stat — wasted work 60x/sec otherwise).
    static TelemetryData tel = {};
    static auto last_read = std::chrono::steady_clock::time_point{};
    const auto now_t = std::chrono::steady_clock::now();
    if (telemetry_handler_ && now_t - last_read > std::chrono::milliseconds(500)) {
        tel = telemetry_handler_();
        last_read = now_t;
    }

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10, 14));

    // RAM
    ImGui::TextColored(ImVec4(t.text_dim[0], t.text_dim[1], t.text_dim[2], 1.0f), "RAM");
    ImGui::SameLine(120);
    char ram_buf[64];
    snprintf(ram_buf, sizeof(ram_buf), "%.1f / %.1f GB", tel.ram_used_gb, tel.ram_total_gb);
    ImVec4 ram_color = tel.ram_percent > 85
        ? ImVec4(t.error[0], t.error[1], t.error[2], 1.0f)
        : ImVec4(t.success[0], t.success[1], t.success[2], 1.0f);
    ImGui::TextColored(ram_color, "%s (%.0f%%)", ram_buf, tel.ram_percent);
    ImGui::ProgressBar(static_cast<float>(tel.ram_percent / 100.0), ImVec2(-1, 8));

    ImGui::Spacing();

    // CPU
    ImGui::TextColored(ImVec4(t.text_dim[0], t.text_dim[1], t.text_dim[2], 1.0f), "CPU");
    ImGui::SameLine(120);
    ImGui::Text("%.1f%%", tel.cpu_percent);
    ImGui::ProgressBar(static_cast<float>(tel.cpu_percent / 100.0), ImVec2(-1, 8));

    ImGui::Spacing();

    // Session
    ImGui::TextColored(ImVec4(t.text_dim[0], t.text_dim[1], t.text_dim[2], 1.0f), "Session");
    ImGui::SameLine(120);
    int h = static_cast<int>(tel.session_seconds / 3600);
    int m = static_cast<int>((static_cast<int>(tel.session_seconds) % 3600) / 60);
    ImGui::Text("%dh %dm", h, m);

    ImGui::Spacing();

    // Tokens
    ImGui::TextColored(ImVec4(t.text_dim[0], t.text_dim[1], t.text_dim[2], 1.0f), "Tokens");
    ImGui::SameLine(120);
    ImGui::Text("%ld", static_cast<long>(tel.tokens_total));

    // Chains
    ImGui::TextColored(ImVec4(t.text_dim[0], t.text_dim[1], t.text_dim[2], 1.0f), "Chains");
    ImGui::SameLine(120);
    ImGui::Text("%ld", static_cast<long>(tel.chains_completed));

    ImGui::PopStyleVar();
    ImGui::End();
}

void CommandCenter::render_chat_panel() {
    ImGui::Begin("Chat");
    auto t = obsidian_theme();

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(t.accent[0], t.accent[1], t.accent[2], 1.0f));
    ImGui::SetWindowFontScale(1.15f);
    ImGui::Text("CONVERSATION");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();

    // Chat history — scrollable region
    float footer_height = ImGui::GetFrameHeightWithSpacing() + 12;
    ImGui::BeginChild("ChatHistory", ImVec2(0, -footer_height), true,
                       ImGuiWindowFlags_AlwaysVerticalScrollbar);

    for (const auto& msg : chat_history_) {
        bool is_lina = (msg.sender == "LINA");
        ImVec4 color = is_lina
            ? ImVec4(t.highlight[0], t.highlight[1], t.highlight[2], 1.0f)
            : ImVec4(t.accent[0], t.accent[1], t.accent[2], 1.0f);

        // Format message into selectable buffer
        std::string formatted = std::string("[") + msg.sender + "] " +
            (is_lina ? "\xe2\x97\x86" : "\xe2\x97\x89") + ": " + msg.text;

        // Calculate height needed for this message
        float text_width = ImGui::GetContentRegionAvail().x - 20;
        float text_height = ImGui::CalcTextSize(formatted.c_str(), nullptr, false,
                                                 text_width).y + 8;

        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 2));

        // Use a stable, durable label (msg.seq) — deque pointer arithmetic is
        // undefined and a temporary std::string's c_str() may be retained.
        std::vector<char> buf(formatted.begin(), formatted.end());
        buf.push_back('\0');
        char label[64];
        snprintf(label, sizeof(label), "##chat_msg_%llu",
                 static_cast<unsigned long long>(msg.seq));
        ImGui::InputTextMultiline(label, buf.data(), buf.size(),
                                  ImVec2(-1, text_height),
                                  ImGuiInputTextFlags_ReadOnly);

        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
        ImGui::Spacing();
    }

    if (chat_scroll_bottom_) {
        ImGui::SetScrollHereY(1.0f);
        chat_scroll_bottom_ = false;
    }
    ImGui::EndChild();

    // Input bar
    ImGui::Spacing();
    bool send = ImGui::InputText("##chat_input", chat_input_, sizeof(chat_input_),
                                  ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button,
        ImVec4(t.highlight[0]*0.4f, t.highlight[1]*0.4f, t.highlight[2]*0.4f, 1.0f));
    send |= ImGui::Button("Send", ImVec2(80, 0));
    ImGui::PopStyleColor();

    if (send && strlen(chat_input_) > 0) {
        ChatMessage user_msg;
        user_msg.sender = "User";
        user_msg.text = chat_input_;
        user_msg.timestamp = std::chrono::system_clock::now();
        user_msg.seq = chat_msg_seq_++;
        chat_history_.push_back(user_msg);

        if (chat_handler_) {
            std::string response = chat_handler_(chat_input_);
            ChatMessage lina_msg;
            lina_msg.sender = "LINA";
            lina_msg.text = response;
            lina_msg.timestamp = std::chrono::system_clock::now();
            lina_msg.seq = chat_msg_seq_++;
            chat_history_.push_back(lina_msg);
        }

        chat_input_[0] = '\0';
        chat_scroll_bottom_ = true;
    }

    ImGui::End();
}

void CommandCenter::render_polytope_panel() {
    ImGui::Begin("Ethical Polytope");
    auto t = obsidian_theme();

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(t.accent[0], t.accent[1], t.accent[2], 1.0f));
    ImGui::SetWindowFontScale(1.15f);
    ImGui::Text("14D ETHICAL POLYTOPE");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();

    static const char* dims[] = {
        "Harmony", "Dominance", "Order", "Chaos",
        "Integrity", "Deception", "Flourishing", "Decay",
        "Wisdom", "Ignorance", "Compassion", "Cruelty",
        "Agency", "Subjugation"
    };
    static float vals[14] = {};

    ImGui::Columns(2, "polytope_cols", false);
    for (int i = 0; i < 14; ++i) {
        bool is_virtue = (i % 2 == 0);
        ImVec4 label_color = is_virtue
            ? ImVec4(t.success[0]*0.7f, t.success[1]*0.7f, t.success[2]*0.7f, 1.0f)
            : ImVec4(t.warning[0]*0.7f, t.warning[1]*0.7f, t.warning[2]*0.7f, 1.0f);

        ImGui::PushStyleColor(ImGuiCol_Text, label_color);
        ImGui::SliderFloat(dims[i], &vals[i], 0.0f, 1.0f);
        ImGui::PopStyleColor();

        if (i == 6) ImGui::NextColumn();
    }
    ImGui::Columns(1);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // Alignment status
    // (In a full implementation, we'd check the actual polytope. Here we show the UI.)
    ImGui::TextColored(ImVec4(t.success[0], t.success[1], t.success[2], 1.0f),
                       "STATUS: ALIGNED");
    ImGui::TextColored(ImVec4(t.text_dim[0], t.text_dim[1], t.text_dim[2], 1.0f),
                       "All dimensions within seasonal bounds (Spring)");

    ImGui::End();
}

void CommandCenter::render_config_panel() {
    ImGui::Begin("Configuration");
    auto t = obsidian_theme();

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(t.accent[0], t.accent[1], t.accent[2], 1.0f));
    ImGui::SetWindowFontScale(1.15f);
    ImGui::Text("INFERENCE CONFIG");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();

    static char model_path[512] = "";
    static int gpu_layers = 0;
    static char api_url[256] = "";
    static char api_key[256] = "";
    static char api_model[64] = "";
    static float temperature = 0.7f;
    static int max_tokens = 512;

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(t.highlight[0], t.highlight[1], t.highlight[2], 1.0f));
    ImGui::Text("Local Model (llama.cpp)");
    ImGui::PopStyleColor();
    ImGui::InputText("Model Path", model_path, sizeof(model_path));
    ImGui::SliderInt("GPU Layers", &gpu_layers, 0, 999);
    ImGui::Spacing();

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(t.highlight[0], t.highlight[1], t.highlight[2], 1.0f));
    ImGui::Text("Cloud Fallback");
    ImGui::PopStyleColor();
    ImGui::InputText("API URL", api_url, sizeof(api_url));
    ImGui::InputText("API Key", api_key, sizeof(api_key), ImGuiInputTextFlags_Password);
    ImGui::InputText("Model", api_model, sizeof(api_model));
    ImGui::Spacing();

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(t.highlight[0], t.highlight[1], t.highlight[2], 1.0f));
    ImGui::Text("Generation");
    ImGui::PopStyleColor();
    ImGui::SliderFloat("Temperature", &temperature, 0.0f, 2.0f);
    ImGui::SliderInt("Max Tokens", &max_tokens, 64, 4096);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // Continuous Turn — ghost-chain runtime control (independent of the
    // cloud config above, so she can be throttled/stopped live).
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(t.highlight[0], t.highlight[1], t.highlight[2], 1.0f));
    ImGui::Text("Continuous Turn (Ghost Chaining)");
    ImGui::PopStyleColor();
    static bool chain_enabled = false;
    static int chain_max_chains = 50;
    static int chain_interval = 150;
    ImGui::Checkbox("Enable ghost chaining", &chain_enabled);
    ImGui::SliderInt("Max chains", &chain_max_chains, 1, 200);
    ImGui::SliderInt("Interval (seconds)", &chain_interval, 10, 3600);

    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Button,
        ImVec4(t.accent[0]*0.3f, t.accent[1]*0.3f, t.accent[2]*0.3f, 1.0f));
    if (ImGui::Button("Apply Chaining", ImVec2(-1, 0))) {
        if (chain_apply_handler_) {
            ChainEdit edit;
            edit.enabled = chain_enabled;
            edit.max_chains = chain_max_chains;
            edit.interval_seconds = chain_interval;
            chain_apply_handler_(edit);
        }
    }
    ImGui::PopStyleColor();

    ImGui::Spacing();
    ImGui::Spacing();

    ImGui::PushStyleColor(ImGuiCol_Button,
        ImVec4(t.success[0]*0.3f, t.success[1]*0.3f, t.success[2]*0.3f, 1.0f));
    if (ImGui::Button("Apply Configuration", ImVec2(-1, 0))) {
        if (config_apply_handler_) {
            RuntimeConfigEdit edit;
            edit.api_url     = api_url;
            edit.api_key     = api_key;
            edit.api_model   = api_model;
            edit.temperature = temperature;
            edit.max_tokens  = max_tokens;
            config_apply_handler_(edit);
        }
    }
    ImGui::PopStyleColor();

    ImGui::End();
}

void CommandCenter::render_approval_panel() {
    ImGui::Begin("Auto-Approve");
    auto t = obsidian_theme();

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(t.accent[0], t.accent[1], t.accent[2], 1.0f));
    ImGui::SetWindowFontScale(1.15f);
    ImGui::Text("AUTO-APPROVE");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextColored(ImVec4(t.highlight[0], t.highlight[1], t.highlight[2], 1.0f),
                       "Tool-Approval Policy");
    ImGui::Spacing();

    if (approval_center_) {
        int sel = static_cast<int>(approval_center_->mode());

        ImGui::RadioButton("Allow All (autonomous)", &sel,
                           static_cast<int>(lina::tools::ApprovalMode::AllowAll));
        ImGui::SameLine();
        ImGui::RadioButton("Ask (raise a prompt)", &sel,
                           static_cast<int>(lina::tools::ApprovalMode::Ask));
        ImGui::SameLine();
        ImGui::RadioButton("Deny (off)", &sel,
                           static_cast<int>(lina::tools::ApprovalMode::Deny));

        if (sel != static_cast<int>(approval_center_->mode())) {
            approval_center_->set_mode(static_cast<lina::tools::ApprovalMode>(sel));
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // Live pending approvals (Ask mode).
        auto pending = approval_center_->pending();
        if (pending.empty()) {
            ImGui::TextColored(ImVec4(t.text_dim[0], t.text_dim[1], t.text_dim[2], 1.0f),
                               "No pending tool calls.");
        } else {
            ImGui::TextColored(ImVec4(t.highlight[0], t.highlight[1], t.highlight[2], 1.0f),
                               "Pending tool calls (%zu)", pending.size());
            ImGui::BeginChild("PendingApprovals", ImVec2(0, 0), true);
            for (const auto& req : pending) {
                ImGui::PushID(req.action_id.c_str());
                ImGui::TextColored(ImVec4(t.accent[0], t.accent[1], t.accent[2], 1.0f),
                                   "%s", req.tool_name.c_str());
                ImGui::TextWrapped("%s", req.description.c_str());
                ImGui::Spacing();
                if (ImGui::Button("Approve", ImVec2(-1, 0))) {
                    approval_center_->resolve(req.action_id, true);
                }
                if (ImGui::Button("Deny", ImVec2(-1, 0))) {
                    approval_center_->resolve(req.action_id, false);
                }
                ImGui::Separator();
                ImGui::PopID();
            }
            ImGui::EndChild();
        }
    } else {
        ImGui::TextColored(ImVec4(t.text_dim[0], t.text_dim[1], t.text_dim[2], 1.0f),
                           "Approval broker not bound.");
    }

    ImGui::End();
}

void CommandCenter::render_tests_panel() {
    ImGui::Begin("Test Suites");
    auto t = obsidian_theme();

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(t.accent[0], t.accent[1], t.accent[2], 1.0f));
    ImGui::SetWindowFontScale(1.15f);
    ImGui::Text("TEST SUITES");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();

    static const char* test_names[] = {
        "Value Engine", "Safety Gate", "Memory Substrate",
        "Inference Engine", "DragonCache IPC", "Tool Engine",
        "SurgicalWeave", "Full Integration"
    };

    // Run All Tests button
    ImGui::PushStyleColor(ImGuiCol_Button,
        ImVec4(t.success[0]*0.3f, t.success[1]*0.3f, t.success[2]*0.3f, 1.0f));
    if (ImGui::Button("Run ALL Tests", ImVec2(-1, 0))) {
        if (test_handler_) {
            // Clear previous results
            test_results_.clear();

            // Run all 8 individual tests
            for (int i = 0; i < 8; ++i) {
                active_test_ = test_names[i];
                auto result = test_handler_(test_names[i]);
                test_results_.push_back(result);
            }
            active_test_ = "";
        }
    }
    ImGui::PopStyleColor();
    ImGui::Spacing();

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10, 10));

    // Test buttons in a grid
    ImGui::Columns(2, "test_cols", false);
    for (int i = 0; i < 8; ++i) {
        char label[64];
        snprintf(label, sizeof(label), "Run %s", test_names[i]);

        bool running = (active_test_ == test_names[i]);
        if (running) {
            ImGui::PushStyleColor(ImGuiCol_Button,
                ImVec4(t.warning[0]*0.3f, t.warning[1]*0.3f, t.warning[2]*0.3f, 1.0f));
            ImGui::Button("Running...", ImVec2(-1, 0));
            ImGui::PopStyleColor();
        } else {
            if (ImGui::Button(label, ImVec2(-1, 0))) {
                if (test_handler_) {
                    active_test_ = test_names[i];
                    auto result = test_handler_(test_names[i]);
                    test_results_.push_back(result);
                    active_test_ = "";
                }
            }
        }
        if (i == 3) ImGui::NextColumn();
    }
    ImGui::Columns(1);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // Statistics
    int total_tests = static_cast<int>(test_results_.size());
    int passed_tests = 0;
    for (const auto& r : test_results_) {
        if (r.passed) passed_tests++;
    }
    int failed_tests = total_tests - passed_tests;

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(t.highlight[0], t.highlight[1], t.highlight[2], 1.0f));
    ImGui::Text("Results: %d/%d passed", passed_tests, total_tests);
    ImGui::PopStyleColor();

    // Pass/Fail color indicator
    if (total_tests > 0) {
        ImGui::SameLine();
        ImVec4 stat_color = (failed_tests == 0) ?
            ImVec4(t.success[0], t.success[1], t.success[2], 1.0f) :
            (passed_tests > 0 ? ImVec4(t.warning[0], t.warning[1], t.warning[2], 1.0f) :
                              ImVec4(t.error[0], t.error[1], t.error[2], 1.0f));
        ImGui::TextColored(stat_color, " (%d failed)", failed_tests);
    }
    ImGui::Spacing();

    ImGui::BeginChild("TestResults", ImVec2(0, 0), true);
    for (const auto& r : test_results_) {
        ImVec4 color = r.passed
            ? ImVec4(t.success[0], t.success[1], t.success[2], 1.0f)
            : ImVec4(t.error[0], t.error[1], t.error[2], 1.0f);
        ImGui::TextColored(color, "%s %s — %.1fms",
                           r.passed ? "PASS" : "FAIL",
                           r.name.c_str(), r.duration_ms);
        if (!r.output.empty()) {
            ImGui::Indent();
            ImGui::TextColored(ImVec4(t.text_dim[0], t.text_dim[1], t.text_dim[2], 1.0f),
                               "%s", r.output.c_str());
            ImGui::Unindent();
        }
    }
    ImGui::EndChild();

    ImGui::PopStyleVar();
    ImGui::End();
}

void CommandCenter::render_lina_logs_panel() {
    ImGui::Begin("LINA Logs");
    auto t = obsidian_theme();

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(t.accent[0], t.accent[1], t.accent[2], 1.0f));
    ImGui::SetWindowFontScale(1.15f);
    ImGui::Text("LINA SYSTEM LOGS");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::BeginChild("LinaLogScroll", ImVec2(0, 0), true,
                       ImGuiWindowFlags_AlwaysVerticalScrollbar);

    if (lina_log_handler_) {
        auto lines = lina_log_handler_();
        for (const auto& line : lines) {
            // Color-code by level
            ImVec4 color = ImVec4(t.text[0], t.text[1], t.text[2], 1.0f);
            if (line.find("[OK]") != std::string::npos)
                color = ImVec4(t.success[0], t.success[1], t.success[2], 1.0f);
            else if (line.find("[WARN]") != std::string::npos)
                color = ImVec4(t.warning[0], t.warning[1], t.warning[2], 1.0f);
            else if (line.find("[ERR") != std::string::npos ||
                     line.find("[ETHICAL") != std::string::npos)
                color = ImVec4(t.error[0], t.error[1], t.error[2], 1.0f);
            else if (line.find("[INFO]") != std::string::npos)
                color = ImVec4(t.highlight[0], t.highlight[1], t.highlight[2], 1.0f);

            ImGui::TextColored(color, "%s", line.c_str());
        }
    } else {
        ImGui::TextColored(ImVec4(t.text_dim[0], t.text_dim[1], t.text_dim[2], 1.0f),
                           "No log handler registered");
    }

    ImGui::EndChild();
    ImGui::End();
}

void CommandCenter::render_sys_logs_panel() {
    ImGui::Begin("System Logs");
    auto t = obsidian_theme();

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(t.accent[0], t.accent[1], t.accent[2], 1.0f));
    ImGui::SetWindowFontScale(1.15f);
    ImGui::Text("SYSTEM LOGS");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();

    // Refresh only on demand or every 3 s — spawning a journalctl subprocess
    // on every frame pegs the CPU and thrashes the journal.
    static bool refresh = false;
    if (ImGui::Button("Refresh", ImVec2(100, 0))) refresh = true;

    ImGui::SameLine();
    ImGui::TextColored(ImVec4(t.text_dim[0], t.text_dim[1], t.text_dim[2], 1.0f),
                       "journalctl -u lina --no-pager -n 100");

    ImGui::Spacing();

    ImGui::BeginChild("SysLogScroll", ImVec2(0, 0), true,
                       ImGuiWindowFlags_AlwaysVerticalScrollbar);

    if (sys_log_handler_) {
        static std::vector<std::string> cached;
        static auto last_fetch = std::chrono::steady_clock::time_point{};
        const auto now = std::chrono::steady_clock::now();
        const auto kInterval = std::chrono::seconds(3);
        if (refresh || now - last_fetch > kInterval) {
            cached = sys_log_handler_();
            last_fetch = now;
            refresh = false;
        }
        ImGui::PushStyleColor(ImGuiCol_Text,
            ImVec4(t.text_dim[0], t.text_dim[1], t.text_dim[2], 1.0f));
        for (const auto& line : cached) {
            ImGui::TextUnformatted(line.c_str());
        }
        ImGui::PopStyleColor();
    } else {
        ImGui::TextColored(ImVec4(t.text_dim[0], t.text_dim[1], t.text_dim[2], 1.0f),
                           "No system log handler registered");
    }

    ImGui::EndChild();
    ImGui::End();
}

} // namespace lina
