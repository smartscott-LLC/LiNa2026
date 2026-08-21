#pragma once

#include <string>
#include <functional>

struct GLFWwindow;

namespace lina {

struct ThemeColors {
    float bg[4];
    float accent[4];
    float highlight[4];
    float text[4];
};

class CommandCenter {
public:
    CommandCenter();
    ~CommandCenter();

    bool init(int width = 1600, int height = 900,
              const std::string& title = "LINA — Obsidian Command Center");

    void set_render_callback(std::function<void()> cb);

    void run();
    void shutdown();

    bool is_running() const;

    static ThemeColors obsidian_theme();

private:
    void setup_theme();
    void render_frame();

    GLFWwindow* window_ = nullptr;
    std::function<void()> render_cb_;
    bool running_ = false;
};

} // namespace lina
