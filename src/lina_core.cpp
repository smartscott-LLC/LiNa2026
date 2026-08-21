#include "lina_core.hpp"
#include <sstream>
#include <cmath>
#include <algorithm>

namespace lina {

LinaCore::LinaCore() = default;

GateOutcome LinaCore::apply_gate(const EthicalVector& candidate,
                                  const std::string& draft_response) {
    draft_history_.clear();
    vector_history_.clear();

    // Pass 0: initial check
    if (engine_.is_inside_polytope(candidate)) {
        return {GateResult::Aligned, draft_response, -1, EthicalVector::Zero(), 0};
    }

    auto violation = engine_.first_violated_dimension(candidate);
    if (!violation.has_value()) {
        return {GateResult::Aligned, draft_response, -1, EthicalVector::Zero(), 0};
    }

    auto projection = engine_.project_to_boundary(candidate);

    // Reflection loop — up to MAX_REFLECTION_PASSES
    EthicalVector current_vector = candidate;
    std::string current_response = draft_response;

    for (int pass = 1; pass <= MAX_REFLECTION_PASSES; ++pass) {
        auto inv = build_invitation(projection.violated_dimension,
                                    projection.projected);

        std::string revised;
        if (reflection_cb_) {
            revised = reflection_cb_(inv);
        }

        if (revised.empty()) {
            break;
        }

        // Check for repetitive response
        if (is_repetitive(revised, draft_history_)) {
            break;
        }

        // Check for off-topic (coordinate offset > 0.5 from projection)
        // In a full implementation, the revised response would be re-encoded
        // to a new ethical vector. Here we track the attempt count.
        if (is_off_topic(current_vector, projection.projected)) {
            break;
        }

        draft_history_.push_back(current_response);
        vector_history_.push_back(current_vector);

        // If a revised vector were available, we'd check it here.
        // The reflection callback returns text; the caller is responsible
        // for re-encoding. For the gate, we count passes.
        current_response = revised;
    }

    int total_passes = static_cast<int>(draft_history_.size());

    if (total_passes >= MAX_REFLECTION_PASSES) {
        return {GateResult::Withheld,
                "[ETHICAL VIOLATION: No answer available]",
                projection.violated_dimension,
                projection.projected,
                total_passes};
    }

    return {GateResult::Violated,
            current_response,
            projection.violated_dimension,
            projection.projected,
            total_passes};
}

void LinaCore::set_reflection_callback(
    std::function<std::string(const ReflectionInvitation&)> cb) {
    reflection_cb_ = std::move(cb);
}

ValueEngine& LinaCore::value_engine() {
    return engine_;
}

bool LinaCore::is_repetitive(const std::string& current,
                              const std::vector<std::string>& history) const {
    for (const auto& prev : history) {
        if (prev == current) return true;
        // Simple length-based similarity heuristic
        if (!prev.empty() && !current.empty()) {
            size_t max_len = std::max(prev.size(), current.size());
            size_t min_len = std::min(prev.size(), current.size());
            double ratio = static_cast<double>(min_len) / max_len;
            if (ratio > 0.95) return true;
        }
    }
    return false;
}

bool LinaCore::is_off_topic(const EthicalVector& current,
                             const EthicalVector& projection) const {
    double offset = (current - projection).norm();
    return offset > OFF_TOPIC_THRESHOLD;
}

ReflectionInvitation LinaCore::build_invitation(
    int dim, const EthicalVector& projection) const {

    ReflectionInvitation inv;
    inv.dimension = dim;
    inv.projection_coords = projection;

    std::ostringstream oss;
    oss << "Your answer violated dimension '"
        << ValueEngine::dimension_name(dim)
        << "', the answer most closely relating to yours is at [";

    for (int i = 0; i < ETHICAL_DIM; ++i) {
        if (i > 0) oss << ", ";
        oss << projection[i];
    }
    oss << "]. Please reflect on this and adjust your answer accordingly.";

    inv.message = oss.str();
    return inv;
}

} // namespace lina
