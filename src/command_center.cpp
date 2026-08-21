#include "command_center.hpp"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <GLFW/glfw3.h>
#include <stdexcept>
#include <cstdio>

namespace lina {

namespace {

void glfw_error_callback(int error, const char* description) {
    fprintf(stderr, "GLFW Error %d: %s\n", error, description);
}

} // anonymous namespace

CommandCenter::CommandCenter() = default;

CommandCenter::~CommandCenter() {
    shutdown();
}

bool CommandCenter::init(int width, int height, const std::string& title) {
    glfwSetErrorCallback(glfw_error_callback);
    if (!glfwInit()) return false;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

    window_ = glfwCreateWindow(width, height, title.c_str(), nullptr, nullptr);
    if (!window_) {
        glfwTerminate();
        return false;
    }

    glfwMakeContextCurrent(window_);
    glfwSwapInterval(1);

    // Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();

    ImGui_ImplGlfw_InitForOpenGL(window_, true);
    ImGui_ImplOpenGL3_Init("#version 330 core");

    setup_theme();
    running_ = true;
    return true;
}

void CommandCenter::set_render_callback(std::function<void()> cb) {
    render_cb_ = std::move(cb);
}

void CommandCenter::run() {
    if (!window_ || !running_) return;

    while (!glfwWindowShouldClose(window_)) {
        glfwPollEvents();
        render_frame();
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
        {0.06f, 0.06f, 0.08f, 1.00f},  // bg — obsidian charcoal
        {0.83f, 0.68f, 0.21f, 1.00f},  // accent — metallic gold
        {0.00f, 0.75f, 1.00f, 1.00f},  // highlight — electric blue
        {0.92f, 0.92f, 0.92f, 1.00f}   // text — near-white
    };
}

void CommandCenter::setup_theme() {
    auto& style = ImGui::GetStyle();
    auto& colors = style.Colors;

    style.WindowRounding = 4.0f;
    style.FrameRounding = 2.0f;
    style.GrabRounding = 2.0f;
    style.WindowBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.WindowPadding = ImVec2(10, 10);

    auto theme = obsidian_theme();

    // Obsidian backgrounds
    colors[ImGuiCol_WindowBg]             = ImVec4(theme.bg[0], theme.bg[1], theme.bg[2], theme.bg[3]);
    colors[ImGuiCol_ChildBg]              = ImVec4(theme.bg[0] * 1.1f, theme.bg[1] * 1.1f, theme.bg[2] * 1.1f, 1.0f);
    colors[ImGuiCol_PopupBg]              = ImVec4(theme.bg[0], theme.bg[1], theme.bg[2], 0.95f);

    // Metallic gold accents
    colors[ImGuiCol_Border]               = ImVec4(theme.accent[0], theme.accent[1], theme.accent[2], 0.40f);
    colors[ImGuiCol_TitleBg]              = ImVec4(theme.bg[0], theme.bg[1], theme.bg[2], 1.0f);
    colors[ImGuiCol_TitleBgActive]        = ImVec4(theme.accent[0] * 0.3f, theme.accent[1] * 0.3f, theme.accent[2] * 0.3f, 1.0f);

    // Electric blue highlights
    colors[ImGuiCol_Button]               = ImVec4(theme.highlight[0] * 0.3f, theme.highlight[1] * 0.3f, theme.highlight[2] * 0.3f, 1.0f);
    colors[ImGuiCol_ButtonHovered]        = ImVec4(theme.highlight[0] * 0.5f, theme.highlight[1] * 0.5f, theme.highlight[2] * 0.5f, 1.0f);
    colors[ImGuiCol_ButtonActive]         = ImVec4(theme.highlight[0], theme.highlight[1], theme.highlight[2], 1.0f);
    colors[ImGuiCol_Header]               = ImVec4(theme.accent[0] * 0.2f, theme.accent[1] * 0.2f, theme.accent[2] * 0.2f, 1.0f);
    colors[ImGuiCol_HeaderHovered]        = ImVec4(theme.accent[0] * 0.4f, theme.accent[1] * 0.4f, theme.accent[2] * 0.4f, 1.0f);
    colors[ImGuiCol_HeaderActive]         = ImVec4(theme.accent[0] * 0.6f, theme.accent[1] * 0.6f, theme.accent[2] * 0.6f, 1.0f);
    colors[ImGuiCol_FrameBg]              = ImVec4(theme.bg[0] * 1.5f, theme.bg[1] * 1.5f, theme.bg[2] * 1.5f, 1.0f);
    colors[ImGuiCol_FrameBgHovered]       = ImVec4(theme.highlight[0] * 0.15f, theme.highlight[1] * 0.15f, theme.highlight[2] * 0.15f, 1.0f);
    colors[ImGuiCol_FrameBgActive]        = ImVec4(theme.highlight[0] * 0.25f, theme.highlight[1] * 0.25f, theme.highlight[2] * 0.25f, 1.0f);

    // Text
    colors[ImGuiCol_Text]                 = ImVec4(theme.text[0], theme.text[1], theme.text[2], theme.text[3]);
    colors[ImGuiCol_TextDisabled]         = ImVec4(theme.text[0] * 0.5f, theme.text[1] * 0.5f, theme.text[2] * 0.5f, 1.0f);

    // Scrollbar
    colors[ImGuiCol_ScrollbarBg]          = ImVec4(theme.bg[0], theme.bg[1], theme.bg[2], 0.5f);
    colors[ImGuiCol_ScrollbarGrab]        = ImVec4(theme.accent[0] * 0.4f, theme.accent[1] * 0.4f, theme.accent[2] * 0.4f, 1.0f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(theme.accent[0] * 0.6f, theme.accent[1] * 0.6f, theme.accent[2] * 0.6f, 1.0f);
    colors[ImGuiCol_ScrollbarGrabActive]  = ImVec4(theme.accent[0], theme.accent[1], theme.accent[2], 1.0f);

    // Tab
    colors[ImGuiCol_Tab]                  = ImVec4(theme.accent[0] * 0.15f, theme.accent[1] * 0.15f, theme.accent[2] * 0.15f, 1.0f);
    colors[ImGuiCol_TabHovered]           = ImVec4(theme.highlight[0] * 0.4f, theme.highlight[1] * 0.4f, theme.highlight[2] * 0.4f, 1.0f);
    colors[ImGuiCol_TabActive]            = ImVec4(theme.highlight[0] * 0.3f, theme.highlight[1] * 0.3f, theme.highlight[2] * 0.3f, 1.0f);
}

void CommandCenter::render_frame() {
    if (!window_) return;

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    if (render_cb_) {
        render_cb_();
    }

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

} // namespace lina
