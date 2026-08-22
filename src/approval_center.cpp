#include "approval_center.hpp"

#include <chrono>

namespace lina::tools {

const char* approval_mode_name(ApprovalMode m) {
    switch (m) {
        case ApprovalMode::AllowAll: return "Allow All";
        case ApprovalMode::Ask:      return "Ask";
        case ApprovalMode::Deny:     return "Deny";
    }
    return "Allow All";
}

ApprovalDecision ApprovalCenter::decide(const ApprovalRequest& req) {
    const ApprovalMode mode = mode_.load(std::memory_order_acquire);
    if (mode == ApprovalMode::AllowAll) return ApprovalDecision::Approved;
    if (mode == ApprovalMode::Deny)     return ApprovalDecision::Denied;

    // Ask mode: enqueue and block until the human decides (or times out).
    std::unique_lock<std::mutex> lock(mutex_);
    Pending p;
    p.request = req;
    p.decided = false;
    pending_.push_back(p);
    Pending* mine = &pending_.back();

    // 120 s cap so a forgotten prompt cannot wedge a worker forever.
    const auto done = std::chrono::steady_clock::now() + std::chrono::seconds(120);
    if (!cv_.wait_until(lock, done, [mine] { return mine->decided; })) {
        // Timed out: drop this pending entry.
        mine->decided = true;
        mine->decision = ApprovalDecision::TimedOut;
    }

    const ApprovalDecision result = mine->decision;
    pending_.erase(
        std::remove_if(pending_.begin(), pending_.end(),
                       [](const Pending& e) { return e.decided; }),
        pending_.end());
    return result;
}

std::vector<ApprovalRequest> ApprovalCenter::pending() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<ApprovalRequest> out;
    out.reserve(pending_.size());
    for (const auto& p : pending_) out.push_back(p.request);
    return out;
}

void ApprovalCenter::resolve(const std::string& action_id, bool approve) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& p : pending_) {
            if (!p.request.action_id.empty() &&
                p.request.action_id == action_id) {
                p.decided = true;
                p.decision = approve ? ApprovalDecision::Approved
                                     : ApprovalDecision::Denied;
            }
        }
    }
    cv_.notify_all();
}

void ApprovalCenter::dismiss_all() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& p : pending_) {
            if (!p.decided) {
                p.decided = true;
                p.decision = ApprovalDecision::TimedOut;
            }
        }
    }
    cv_.notify_all();
}

} // namespace lina::tools
