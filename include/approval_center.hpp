#pragma once

#include "approval_gate.hpp"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <vector>

namespace lina::tools {

// Runtime approval policy, selectable from the Obsidian Command Center's
// Auto-Approve panel. This is the single switch that gives Scott control over
// LINA's hands:
//   AllowAll — every tool call is approved (unattended autonomous operation).
//   Ask      — each tool call surfaces a prompt in the UI and BLOCKS until a
//              human clicks Approve / Deny (or it times out).
//   Deny     — every tool call is rejected outright.
enum class ApprovalMode {
    AllowAll,
    Ask,
    Deny
};

const char* approval_mode_name(ApprovalMode m);

// A thread-safe broker between the tool engine (worker threads) and the UI
// (main loop). It applies the current mode and, in Ask mode, exposes pending
// requests that the UI renders with App/Deny buttons.
class ApprovalCenter {
public:
    ApprovalCenter() = default;

    // Mode control (safe to call from any thread).
    void set_mode(ApprovalMode m) { mode_.store(m, std::memory_order_release); }
    ApprovalMode mode() const { return mode_.load(std::memory_order_acquire); }

    // Bind this as the tool engine's ApprovalHandler.
    ApprovalDecision decide(const ApprovalRequest& req);

    // UI-side: snapshot of currently pending requests (Ask mode), oldest first.
    std::vector<ApprovalRequest> pending() const;

    // UI-side: resolve a pending request (Approve / Deny). Wakes the waiting
    // worker. No-op if the id is unknown.
    void resolve(const std::string& action_id, bool approve);

    // Release every waiting worker as TimedOut (e.g. on shutdown).
    void dismiss_all();

private:
    struct Pending {
        ApprovalRequest request;
        bool decided = false;
        ApprovalDecision decision = ApprovalDecision::Denied;
    };

    std::atomic<ApprovalMode> mode_{ApprovalMode::AllowAll};
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::vector<Pending> pending_;
};

} // namespace lina::tools
