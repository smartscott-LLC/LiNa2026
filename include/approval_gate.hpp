#pragma once

#include <functional>
#include <string>

namespace lina::tools {

enum class ApprovalDecision {
    Approved,
    Denied,
    TimedOut
};

struct ApprovalRequest {
    std::string action_id;
    std::string tool_name;
    std::string description;
};

// Approval handler callback: takes a request, returns a decision.
using ApprovalHandler = std::function<ApprovalDecision(const ApprovalRequest&)>;

// Default auto-approve handler (always returns Approved).
inline ApprovalDecision auto_approve(const ApprovalRequest&) {
    return ApprovalDecision::Approved;
}

} // namespace lina::tools
