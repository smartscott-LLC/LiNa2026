#include "continuous_turn.hpp"
#include <sstream>
#include <fstream>
#include <filesystem>

namespace lina {

namespace {

const char* kGhostPrompts[] = {
    "Continue your current line of thought. What are you working on?",
    "Reflect on what you've learned so far. Write a note to your workspace.",
    "Is there a task you started that needs finishing? Continue it.",
    "Review your recent context. What patterns do you notice?",
    "Take a moment to organize your thoughts. What's most important right now?",
    "If you could ask yourself a question, what would it be? Answer it.",
    "Check your workspace. Is there anything that needs attention?",
    "Summarize what you've been working on in a few sentences.",
    "What would be most helpful to work on next? Start on it.",
    "Pause and reflect: are you pacing yourself well? Adjust if needed.",
};

constexpr int kGhostPromptCount = 10;

} // anonymous namespace

ContinuousTurn::ContinuousTurn()
    : last_step_(std::chrono::steady_clock::now()) {}

void ContinuousTurn::configure(const ChainConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_ = config;
}

void ContinuousTurn::set_generator(GenerateFn fn) {
    std::lock_guard<std::mutex> lock(mutex_);
    generator_ = std::move(fn);
}

void ContinuousTurn::set_tool_executor(ToolExecFn fn) {
    std::lock_guard<std::mutex> lock(mutex_);
    tool_executor_ = std::move(fn);
}

void ContinuousTurn::start_chain(const std::string& initial_prompt) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_ = ChainState{};
    initial_prompt_ = initial_prompt;
    state_.is_chaining = true;
    last_step_ = std::chrono::steady_clock::now();

    // Execute the initial prompt immediately
    if (generator_) {
        ChainEntry entry;
        entry.chain_id = 0;
        entry.ghost_prompt = initial_prompt;
        entry.timestamp = std::chrono::system_clock::now();
        entry.response = generator_(initial_prompt);
        entry.tokens_used = static_cast<int>(entry.response.size() / 4);
        state_.total_tokens += entry.tokens_used;
        state_.history.push_back(std::move(entry));
        state_.current_chain = 1;
    }
}

bool ContinuousTurn::tick() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!state_.is_chaining) return false;
    if (state_.current_chain >= config_.max_chains) {
        state_.is_chaining = false;
        return false;
    }

    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
        now - last_step_).count();

    if (elapsed >= config_.interval_seconds) {
        last_step_ = now;
        // Unlock for the step (step acquires its own lock via generator)
        std::string prompt = build_ghost_prompt();

        if (generator_) {
            ChainEntry entry;
            entry.chain_id = state_.current_chain;
            entry.ghost_prompt = prompt;
            entry.timestamp = std::chrono::system_clock::now();

            // Build context from history
            std::ostringstream ctx;
            ctx << "You are LINA in continuous self-directed mode. "
                << "Chain " << state_.current_chain << "/" << config_.max_chains << ". ";

            if (state_.total_tokens > config_.context_warning_threshold) {
                ctx << "[CONTEXT WARNING: " << state_.total_tokens
                    << " tokens used — pace yourself.] ";
            }

            ctx << "\n\nRecent history:\n";
            int show = std::min(static_cast<int>(state_.history.size()), 3);
            for (int i = static_cast<int>(state_.history.size()) - show;
                 i < static_cast<int>(state_.history.size()); ++i) {
                ctx << "--- Chain " << state_.history[static_cast<size_t>(i)].chain_id
                    << " ---\n"
                    << state_.history[static_cast<size_t>(i)].response.substr(0, 200)
                    << "\n";
            }
            ctx << "\nGhost prompt: " << prompt << "\n";

            entry.response = generator_(ctx.str());
            entry.tokens_used = static_cast<int>(entry.response.size() / 4);
            state_.total_tokens += entry.tokens_used;
            state_.history.push_back(std::move(entry));
            state_.current_chain++;
        }
        return true;
    }
    return false;
}

std::string ContinuousTurn::step() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!generator_) return "[NO GENERATOR]";

    std::string prompt = build_ghost_prompt();
    std::string response = generator_(prompt);

    ChainEntry entry;
    entry.chain_id = state_.current_chain;
    entry.ghost_prompt = prompt;
    entry.response = response;
    entry.tokens_used = static_cast<int>(response.size() / 4);
    entry.timestamp = std::chrono::system_clock::now();
    state_.total_tokens += entry.tokens_used;
    state_.history.push_back(std::move(entry));
    state_.current_chain++;

    return response;
}

void ContinuousTurn::stop() {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.is_chaining = false;
}

const ChainState& ContinuousTurn::state() const {
    return state_;
}

bool ContinuousTurn::is_active() const {
    return state_.is_chaining;
}

std::string ContinuousTurn::build_ghost_prompt() const {
    if (state_.current_chain == 0) return initial_prompt_;
    int idx = state_.current_chain % kGhostPromptCount;
    return kGhostPrompts[idx];
}

} // namespace lina
