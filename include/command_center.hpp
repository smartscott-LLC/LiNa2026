#pragma once

#include <string>
#include <functional>
#include <vector>
#include <deque>
#include <chrono>
#include <mutex>

#include "approval_center.hpp"

struct GLFWwindow;

namespace lina {

struct ThemeColors {
    float bg[4];
    float bg_alt[4];
    float accent[4];
    float highlight[4];
    float text[4];
    float text_dim[4];
    float success[4];
    float warning[4];
    float error[4];
};

struct ChatMessage {
    std::string sender;  // "LINA" or "User"
    std::string text;
    std::chrono::system_clock::time_point timestamp;
    uint64_t seq = 0;    // stable per-message id (for ImGui widget IDs)
};

struct TelemetryData {
    double ram_used_gb;
    double ram_total_gb;
    double ram_percent;
    double cpu_percent;
    double session_seconds;
    int64_t tokens_total;
    int64_t chains_completed;
    int model_vram_mb;
};

struct TestResult {
    std::string name;
    bool passed;
    std::string output;
    double duration_ms;
};

// Editable inference settings surfaced by the Configuration panel.
struct RuntimeConfigEdit {
    std::string api_url;
    std::string api_key;
    std::string api_model;
    float temperature = 0.7f;
    int max_tokens = 512;
};

using ConfigApplyFn = std::function<void(const RuntimeConfigEdit&)>;

// Continuous-turn (ghost-chain) runtime settings editable from the center.
struct ChainEdit {
    bool enabled = false;
    int max_chains = 50;
    int interval_seconds = 150;
};
using ChainApplyFn = std::function<void(const ChainEdit&)>;

class CommandCenter {
public:
    CommandCenter();
    ~CommandCenter();

    bool init(int width = 1920, int height = 1080,
              const std::string& title = "LINA — Obsidian Command Center");

    // Callbacks
    using ChatFn = std::function<std::string(const std::string&)>;
    using TestFn = std::function<TestResult(const std::string&)>;
    using TelemetryFn = std::function<TelemetryData()>;
    using LogFn = std::function<std::vector<std::string>()>;

    void set_chat_handler(ChatFn fn);
    void set_test_handler(TestFn fn);
    void set_telemetry_handler(TelemetryFn fn);
    void set_lina_log_handler(LogFn fn);
    void set_sys_log_handler(LogFn fn);

    // Bind the tool approval broker so the Auto-Approve panel can set the
    // policy and surface per-call prompts (Ask mode).
    void set_approval_center(lina::tools::ApprovalCenter* ac);

    // Bind a handler that commits the Configuration panel's edits to the
    // live inference engine (cloud endpoint/key/model + generation params).
    void set_config_apply_handler(ConfigApplyFn fn);

    // Bind a handler that applies the Continuous-Turn (ghost-chain) edits
    // (enable/disable + max chains + interval) to the live chain.
    void set_chain_apply_handler(ChainApplyFn fn);

    // Status data (set from main loop)
    void set_status(const std::string& key, const std::string& value, bool ok);

    void run();
    void shutdown();
    bool is_running() const;

    static ThemeColors obsidian_theme();

private:
    void setup_theme();
    void render_menubar();
    void render_status_panel();
    void render_telemetry_panel();
    void render_chat_panel();
    void render_polytope_panel();
    void render_config_panel();
    void render_approval_panel();
    void render_tests_panel();
    void render_lina_logs_panel();
    void render_sys_logs_panel();

    GLFWwindow* window_ = nullptr;
    bool running_ = false;

    // Chat state
    std::deque<ChatMessage> chat_history_;
    char chat_input_[2048] = "";
    bool chat_scroll_bottom_ = true;
    uint64_t chat_msg_seq_ = 0;
    ChatFn chat_handler_;

    // Test state
    std::vector<TestResult> test_results_;
    std::string active_test_;
    TestFn test_handler_;

    // Telemetry
    TelemetryFn telemetry_handler_;

    // Logs
    LogFn lina_log_handler_;
    LogFn sys_log_handler_;
    int lina_log_scroll_ = 0;
    int sys_log_scroll_ = 0;

    // Status items
    struct StatusItem {
        std::string key;
        std::string value;
        bool ok;
    };
    std::vector<StatusItem> status_items_;
    std::mutex status_mutex_;

    // Tool approval broker (owned by main.cpp; the panel only drives it).
    lina::tools::ApprovalCenter* approval_center_ = nullptr;

    // Configuration apply handler (owned by main.cpp).
    ConfigApplyFn config_apply_handler_;

    // Continuous-turn apply handler (owned by main.cpp).
    ChainApplyFn chain_apply_handler_;

    // Session tracking
    std::chrono::steady_clock::time_point session_start_;
};

} // namespace lina
