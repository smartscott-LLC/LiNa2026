#pragma once

#include <string>
#include <vector>
#include <functional>
#include <chrono>
#include <mutex>

namespace lina {

struct ChainConfig {
    int max_chains = 50;
    int interval_seconds = 180;       // ghost prompt every 3 minutes
    int context_warning_threshold = 3500; // warn when context approaches this
    std::string workspace_dir;
};

struct ChainEntry {
    int chain_id;
    std::string ghost_prompt;
    std::string response;
    std::vector<std::string> tool_calls;
    int tokens_used;
    std::chrono::system_clock::time_point timestamp;
};

struct ChainState {
    int current_chain = 0;
    int total_tokens = 0;
    bool is_chaining = false;
    std::vector<ChainEntry> history;
};

class ContinuousTurn {
public:
    ContinuousTurn();

    void configure(const ChainConfig& config);

    using GenerateFn = std::function<std::string(const std::string& prompt)>;
    using ToolExecFn = std::function<std::string(const std::string& tool_call)>;

    void set_generator(GenerateFn fn);
    void set_tool_executor(ToolExecFn fn);

    // Start a new chain session with an initial prompt
    void start_chain(const std::string& initial_prompt);

    // Tick — call periodically. Returns true if a ghost prompt was fired.
    bool tick();

    // Force a chain step now (for testing)
    std::string step();

    // Stop chaining
    void stop();

    const ChainState& state() const;
    bool is_active() const;

    // Build the ghost prompt for the current chain position
    std::string build_ghost_prompt() const;

private:
    ChainConfig config_;
    ChainState state_;
    GenerateFn generator_;
    ToolExecFn tool_executor_;
    std::mutex mutex_;
    std::chrono::steady_clock::time_point last_step_;
    std::string initial_prompt_;
};

} // namespace lina
