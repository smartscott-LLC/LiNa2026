#pragma once

#include "value_engine.hpp"
#include <string>
#include <vector>
#include <functional>

namespace lina {

enum class GateResult {
    Aligned,
    Violated,
    Withheld
};

struct GateOutcome {
    GateResult result;
    std::string response;
    int violated_dimension = -1;
    EthicalVector projection_coords;
    int reflection_passes = 0;
};

struct ReflectionInvitation {
    int dimension;
    EthicalVector projection_coords;
    std::string message;
};

constexpr int MAX_REFLECTION_PASSES = 3;
constexpr double OFF_TOPIC_THRESHOLD = 0.5;

class LinaCore {
public:
    LinaCore();

    GateOutcome apply_gate(const EthicalVector& candidate,
                           const std::string& draft_response);

    void set_reflection_callback(
        std::function<std::string(const ReflectionInvitation&)> cb);

    ValueEngine& value_engine();

private:
    bool is_repetitive(const std::string& current,
                       const std::vector<std::string>& history) const;

    bool is_off_topic(const EthicalVector& current,
                      const EthicalVector& projection) const;

    ReflectionInvitation build_invitation(int dim,
                                          const EthicalVector& projection) const;

    ValueEngine engine_;
    std::function<std::string(const ReflectionInvitation&)> reflection_cb_;
    std::vector<std::string> draft_history_;
    std::vector<EthicalVector> vector_history_;
};

} // namespace lina
