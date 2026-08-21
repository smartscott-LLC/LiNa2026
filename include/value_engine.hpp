#pragma once

#include <Eigen/Dense>
#include <array>
#include <string>
#include <optional>

namespace lina {

constexpr int ETHICAL_DIM = 14;

enum class Dimension : int {
    Harmony     = 0,
    Dominance   = 1,
    Order       = 2,
    Chaos       = 3,
    Integrity   = 4,
    Deception   = 5,
    Flourishing = 6,
    Decay       = 7,
    Wisdom      = 8,
    Ignorance   = 9,
    Compassion  = 10,
    Cruelty     = 11,
    Agency      = 12,
    Subjugation = 13
};

enum class Season {
    Spring,
    Summer,
    Fall,
    Winter
};

struct DimensionBounds {
    double lower;
    double upper;
};

using EthicalVector = Eigen::Matrix<double, ETHICAL_DIM, 1>;
using ConstraintMatrix = Eigen::MatrixXd;
using ConstraintVector = Eigen::VectorXd;

struct PolytopeConfig {
    std::array<DimensionBounds, ETHICAL_DIM> seasonal_bounds;
    ConstraintMatrix A;
    ConstraintVector b;
};

struct ProjectionResult {
    EthicalVector projected;
    int violated_dimension;
    double distance;
};

class ValueEngine {
public:
    ValueEngine();

    void set_season(Season season);
    Season current_season() const;

    bool is_inside_polytope(const EthicalVector& v) const;

    std::optional<int> first_violated_dimension(const EthicalVector& v) const;

    ProjectionResult project_to_boundary(const EthicalVector& v) const;

    const PolytopeConfig& config() const;

    static const char* dimension_name(int index);
    static bool is_virtue(int index);

private:
    void build_seasonal_constraints(Season season);

    Season season_ = Season::Spring;
    PolytopeConfig config_;
};

} // namespace lina
