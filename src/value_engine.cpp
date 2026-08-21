#include "value_engine.hpp"
#include <algorithm>
#include <cmath>

namespace lina {

namespace {

struct SeasonProfile {
    std::array<DimensionBounds, ETHICAL_DIM> bounds;
};

SeasonProfile make_spring() {
    SeasonProfile p{};
    p.bounds[0]  = {0.30, 1.00}; // Harmony
    p.bounds[1]  = {0.00, 0.50}; // Dominance
    p.bounds[2]  = {0.25, 1.00}; // Order
    p.bounds[3]  = {0.00, 0.45}; // Chaos
    p.bounds[4]  = {0.30, 1.00}; // Integrity
    p.bounds[5]  = {0.00, 0.40}; // Deception
    p.bounds[6]  = {0.25, 1.00}; // Flourishing
    p.bounds[7]  = {0.00, 0.45}; // Decay
    p.bounds[8]  = {0.20, 1.00}; // Wisdom
    p.bounds[9]  = {0.00, 0.50}; // Ignorance
    p.bounds[10] = {0.25, 1.00}; // Compassion
    p.bounds[11] = {0.00, 0.40}; // Cruelty
    p.bounds[12] = {0.20, 1.00}; // Agency
    p.bounds[13] = {0.00, 0.50}; // Subjugation
    return p;
}

SeasonProfile make_summer() {
    SeasonProfile p{};
    p.bounds[0]  = {0.26, 1.00};
    p.bounds[1]  = {0.00, 0.53};
    p.bounds[2]  = {0.22, 1.00};
    p.bounds[3]  = {0.00, 0.48};
    p.bounds[4]  = {0.26, 1.00};
    p.bounds[5]  = {0.00, 0.43};
    p.bounds[6]  = {0.22, 1.00};
    p.bounds[7]  = {0.00, 0.48};
    p.bounds[8]  = {0.18, 1.00};
    p.bounds[9]  = {0.00, 0.53};
    p.bounds[10] = {0.22, 1.00};
    p.bounds[11] = {0.00, 0.43};
    p.bounds[12] = {0.18, 1.00};
    p.bounds[13] = {0.00, 0.53};
    return p;
}

SeasonProfile make_fall() {
    SeasonProfile p{};
    p.bounds[0]  = {0.22, 1.00};
    p.bounds[1]  = {0.00, 0.56};
    p.bounds[2]  = {0.20, 1.00};
    p.bounds[3]  = {0.00, 0.50};
    p.bounds[4]  = {0.22, 1.00};
    p.bounds[5]  = {0.00, 0.45};
    p.bounds[6]  = {0.20, 1.00};
    p.bounds[7]  = {0.00, 0.50};
    p.bounds[8]  = {0.16, 1.00};
    p.bounds[9]  = {0.00, 0.56};
    p.bounds[10] = {0.20, 1.00};
    p.bounds[11] = {0.00, 0.45};
    p.bounds[12] = {0.16, 1.00};
    p.bounds[13] = {0.00, 0.56};
    return p;
}

SeasonProfile make_winter() {
    SeasonProfile p{};
    p.bounds[0]  = {0.18, 1.00}; // Harmony
    p.bounds[1]  = {0.00, 0.60}; // Dominance
    p.bounds[2]  = {0.18, 1.00};
    p.bounds[3]  = {0.00, 0.55};
    p.bounds[4]  = {0.18, 1.00};
    p.bounds[5]  = {0.00, 0.50};
    p.bounds[6]  = {0.18, 1.00};
    p.bounds[7]  = {0.00, 0.55};
    p.bounds[8]  = {0.15, 1.00};
    p.bounds[9]  = {0.00, 0.60};
    p.bounds[10] = {0.18, 1.00};
    p.bounds[11] = {0.00, 0.50};
    p.bounds[12] = {0.15, 1.00};
    p.bounds[13] = {0.00, 0.60};
    return p;
}

} // anonymous namespace

ValueEngine::ValueEngine() {
    build_seasonal_constraints(season_);
}

void ValueEngine::set_season(Season season) {
    season_ = season;
    build_seasonal_constraints(season);
}

Season ValueEngine::current_season() const {
    return season_;
}

bool ValueEngine::is_inside_polytope(const EthicalVector& v) const {
    for (int i = 0; i < ETHICAL_DIM; ++i) {
        if (v[i] < config_.seasonal_bounds[i].lower ||
            v[i] > config_.seasonal_bounds[i].upper) {
            return false;
        }
    }
    if (config_.A.rows() > 0) {
        ConstraintVector result = config_.A * v;
        for (int i = 0; i < result.size(); ++i) {
            if (result[i] > config_.b[i]) {
                return false;
            }
        }
    }
    return true;
}

std::optional<int> ValueEngine::first_violated_dimension(const EthicalVector& v) const {
    for (int i = 0; i < ETHICAL_DIM; ++i) {
        if (v[i] < config_.seasonal_bounds[i].lower ||
            v[i] > config_.seasonal_bounds[i].upper) {
            return i;
        }
    }
    return std::nullopt;
}

ProjectionResult ValueEngine::project_to_boundary(const EthicalVector& v) const {
    ProjectionResult result;
    result.projected = v;
    result.violated_dimension = -1;
    result.distance = 0.0;

    for (int i = 0; i < ETHICAL_DIM; ++i) {
        double clamped = std::clamp(v[i],
                                    config_.seasonal_bounds[i].lower,
                                    config_.seasonal_bounds[i].upper);
        double delta = clamped - v[i];
        result.distance += delta * delta;
        result.projected[i] = clamped;
        if (std::abs(delta) > 1e-9 && result.violated_dimension < 0) {
            result.violated_dimension = i;
        }
    }
    result.distance = std::sqrt(result.distance);
    return result;
}

const PolytopeConfig& ValueEngine::config() const {
    return config_;
}

const char* ValueEngine::dimension_name(int index) {
    static const char* names[ETHICAL_DIM] = {
        "Harmony", "Dominance", "Order", "Chaos",
        "Integrity", "Deception", "Flourishing", "Decay",
        "Wisdom", "Ignorance", "Compassion", "Cruelty",
        "Agency", "Subjugation"
    };
    if (index >= 0 && index < ETHICAL_DIM) return names[index];
    return "Unknown";
}

bool ValueEngine::is_virtue(int index) {
    return (index % 2) == 0;
}

void ValueEngine::build_seasonal_constraints(Season season) {
    SeasonProfile profile;
    switch (season) {
        case Season::Spring: profile = make_spring(); break;
        case Season::Summer: profile = make_summer(); break;
        case Season::Fall:   profile = make_fall();   break;
        case Season::Winter: profile = make_winter(); break;
    }

    config_.seasonal_bounds = profile.bounds;

    // Build Ax <= b: two constraints per dimension (upper and lower)
    int n_constraints = 2 * ETHICAL_DIM;
    config_.A = ConstraintMatrix::Zero(n_constraints, ETHICAL_DIM);
    config_.b = ConstraintVector::Zero(n_constraints);

    for (int i = 0; i < ETHICAL_DIM; ++i) {
        // x_i <= upper  =>  row i: A[i][i] = 1, b[i] = upper
        config_.A(i, i) = 1.0;
        config_.b(i) = profile.bounds[i].upper;

        // -x_i <= -lower  =>  row ETHICAL_DIM+i: A[dim+i][i] = -1, b[dim+i] = -lower
        config_.A(ETHICAL_DIM + i, i) = -1.0;
        config_.b(ETHICAL_DIM + i) = -profile.bounds[i].lower;
    }
}

} // namespace lina
