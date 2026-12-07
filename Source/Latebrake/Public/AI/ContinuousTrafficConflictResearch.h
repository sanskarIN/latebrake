#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace LateBrake::AIResearch {

// Portable game-AI research in a fixed local track frame (metres, seconds).
// Axis-aligned footprints must already conservatively enclose each car's
// orientation throughout the short prediction horizon. No control authority.
struct TrafficAxis {
    double position = 0.0;
    double velocity = 0.0;
    double acceleration = 0.0;
    double halfExtent = 0.0;
    double positionError = 0.0;
    double velocityError = 0.0;
    double accelerationError = 0.0;
};

struct TrafficBody {
    std::uint64_t actor = 0;
    TrafficAxis longitudinal{};
    TrafficAxis lateral{};
};

struct ConflictWindow {
    bool valid = false;
    bool possible = false;
    double firstSeconds = 0.0;
    double lastSeconds = 0.0; // hull of possible intervals, not a continuous claim
};

inline bool InRange(double value, double lo, double hi) noexcept {
    return std::isfinite(value) && value >= lo && value <= hi;
}

inline bool ValidTrafficAxis(const TrafficAxis& a) noexcept {
    return InRange(a.position, -10000.0, 10000.0) &&
           InRange(a.velocity, -200.0, 200.0) &&
           InRange(a.acceleration, -100.0, 100.0) &&
           InRange(a.halfExtent, 0.01, 20.0) &&
           InRange(a.positionError, 0.0, 100.0) &&
           InRange(a.velocityError, 0.0, 100.0) &&
           InRange(a.accelerationError, 0.0, 100.0);
}

inline bool ValidTrafficBody(const TrafficBody& body) noexcept {
    return body.actor != 0 && ValidTrafficAxis(body.longitudinal) &&
           ValidTrafficAxis(body.lateral);
}

namespace detail {
struct Quadratic {
    double c, b, a;
    double At(double t) const noexcept { return std::fma(std::fma(a, t, b), t, c); }
};

// Four quadratic inequalities, at most eight interior roots plus endpoints.
struct Events {
    std::array<double, 10> times{};
    std::size_t count = 0;
    void Add(double t, double horizon) noexcept {
        if (std::isfinite(t) && t > 0.0 && t < horizon && count < times.size())
            times[count++] = t;
    }
};

inline void AddRoots(Quadratic p, double horizon, Events& events) noexcept {
    if (p.a == 0.0) {
        if (p.b != 0.0) events.Add(-p.c / p.b, horizon);
        return;
    }
    const double ac4 = 4.0 * p.a * p.c;
    const double discriminant = std::fma(p.b, p.b, -ac4);
    const double error = 16.0 * std::numeric_limits<double>::epsilon() *
                         (p.b * p.b + std::abs(ac4));
    if (discriminant < -error) return;
    const double root = std::sqrt(std::max(0.0, discriminant));
    if (root == 0.0) {
        events.Add(-p.b / (2.0 * p.a), horizon);
        return;
    }
    // Cancellation-resistant quadratic formula, including c == 0.
    const double q = -0.5 * (p.b + std::copysign(root, p.b));
    if (q != 0.0) {
        events.Add(q / p.a, horizon);
        events.Add(p.c / q, horizon);
    }
}

inline std::array<Quadratic, 2> AxisConstraints(const TrafficAxis& self,
                                                const TrafficAxis& other,
                                                double padding,
                                                double horizon) noexcept {
    const double x = other.position - self.position;
    const double v = other.velocity - self.velocity;
    const double a = 0.5 * (other.acceleration - self.acceleration);
    const double r = self.halfExtent + other.halfExtent + padding +
                     self.positionError + other.positionError;
    const double rv = self.velocityError + other.velocityError;
    const double ra = 0.5 * (self.accelerationError + other.accelerationError);
    // Inflate the spatial envelope to cover rounding in bounded coefficients.
    const double scale = 1.0 + std::abs(x) + r + (std::abs(v) + rv) * horizon +
                         (std::abs(a) + ra) * horizon * horizon;
    const double guard = 1e-10 * scale;
    // Both must be nonnegative: radius(t) +/- relative centre(t).
    return {{{r + guard - x, rv - v, ra - a},
             {r + guard + x, rv + v, ra + a}}};
}
} // namespace detail

inline ConflictWindow PredictTrafficConflict(const TrafficBody& self,
                                             const TrafficBody& other,
                                             double horizon,
                                             double padding = 0.0) noexcept {
    if (!ValidTrafficBody(self) || !ValidTrafficBody(other) || self.actor == other.actor ||
        !InRange(horizon, 0.0, 5.0) || !InRange(padding, 0.0, 20.0)) return {};
    const auto x = detail::AxisConstraints(self.longitudinal, other.longitudinal, padding, horizon);
    const auto y = detail::AxisConstraints(self.lateral, other.lateral, padding, horizon);
    const std::array<detail::Quadratic, 4> constraints{x[0], x[1], y[0], y[1]};
    detail::Events events;
    events.times[events.count++] = 0.0;
    events.times[events.count++] = horizon;
    for (const auto& p : constraints) detail::AddRoots(p, horizon, events);
    // The capacity is ten; a bounded insertion sort avoids generic
    // introsort's speculative out-of-bounds diagnostics on GCC 15.
    for (std::size_t i = 1; i < events.times.size() && i < events.count; ++i) {
        const double key = events.times[i];
        std::size_t j = i;
        while (j > 0 && events.times[j - 1] > key) {
            events.times[j] = events.times[j - 1];
            --j;
        }
        events.times[j] = key;
    }
    const auto feasible = [&](double t) noexcept {
        for (const auto& p : constraints) {
            const double roundoff = 32.0 * std::numeric_limits<double>::epsilon() *
                (1.0 + std::abs(p.c) + std::abs(p.b * t) + std::abs(p.a * t * t));
            if (p.At(t) < -roundoff) return false;
        }
        return true;
    };
    ConflictWindow out;
    out.valid = true;
    const auto include = [&](double first, double last) noexcept {
        if (!out.possible) out.firstSeconds = first;
        out.possible = true;
        out.lastSeconds = last;
    };
    for (std::size_t i = 0; i < events.count; ++i) {
        const double t = events.times[i];
        if (feasible(t)) include(t, t);
        if (i + 1 < events.count) {
            const double end = events.times[i + 1];
            if (end > t && feasible(t + (end - t) * 0.5)) include(t, end);
        }
    }
    return out;
}

inline constexpr std::size_t MaximumTrafficOpponents = 5;
inline constexpr std::size_t MaximumTrafficCandidates = 8;
struct TrafficRoster {
    std::array<TrafficBody, MaximumTrafficOpponents> opponents{};
    std::size_t count = 0;
    bool complete = false; // caller attests all relevant actors were included
};
struct TrafficCandidate {
    TrafficBody self{};
    double preferenceCost = 0.0;
};
struct CandidateConflictReview {
    bool clear = false;
    double earliestSeconds = 0.0;
    std::uint64_t firstActor = 0;
    std::size_t conflicts = 0;
};
struct TrafficCandidateReview {
    bool valid = false;
    bool hasClearCandidate = false;
    std::size_t selected = 0; // meaningful only if hasClearCandidate
    std::array<CandidateConflictReview, MaximumTrafficCandidates> candidates{};
};

// Reject incomplete rosters, duplicated IDs and inconsistent candidate start
// geometry. Deterministic selection: lowest preference cost among clear plans,
// with input order as tie-break. No unsafe fallback or steering/brake command.
inline TrafficCandidateReview ReviewTrafficCandidates(
    const std::array<TrafficCandidate, MaximumTrafficCandidates>& candidates,
    std::size_t count, const TrafficRoster& roster, double horizon,
    double padding = 0.0) noexcept {
    if (!roster.complete || roster.count > roster.opponents.size() || count == 0 ||
        count > candidates.size() || !InRange(horizon, 0.0, 5.0) ||
        !InRange(padding, 0.0, 20.0)) return {};
    const auto& base = candidates[0].self;
    const auto sameStart = [](const TrafficAxis& a, const TrafficAxis& b) noexcept {
        return a.position == b.position && a.velocity == b.velocity &&
               a.halfExtent == b.halfExtent && a.positionError == b.positionError &&
               a.velocityError == b.velocityError && a.accelerationError == b.accelerationError;
    };
    for (std::size_t i = 0; i < roster.count; ++i) {
        const auto& body = roster.opponents[i];
        if (!ValidTrafficBody(body) || body.actor == base.actor) return {};
        for (std::size_t j = 0; j < i; ++j)
            if (body.actor == roster.opponents[j].actor) return {};
    }
    TrafficCandidateReview out;
    double bestCost = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < count; ++i) {
        const auto& candidate = candidates[i];
        if (!ValidTrafficBody(candidate.self) || candidate.self.actor != base.actor ||
            !sameStart(candidate.self.longitudinal, base.longitudinal) ||
            !sameStart(candidate.self.lateral, base.lateral) ||
            !InRange(candidate.preferenceCost, 0.0, 1e9)) return {};
        auto& review = out.candidates[i];
        review.clear = true;
        for (std::size_t j = 0; j < roster.count; ++j) {
            const auto& other = roster.opponents[j];
            const auto conflict = PredictTrafficConflict(candidate.self, other, horizon, padding);
            if (!conflict.valid) return {};
            if (!conflict.possible) continue;
            if (review.clear || conflict.firstSeconds < review.earliestSeconds ||
                (conflict.firstSeconds == review.earliestSeconds && other.actor < review.firstActor)) {
                review.earliestSeconds = conflict.firstSeconds;
                review.firstActor = other.actor;
            }
            review.clear = false;
            ++review.conflicts;
        }
        if (review.clear && candidate.preferenceCost < bestCost) {
            out.hasClearCandidate = true;
            out.selected = i;
            bestCost = candidate.preferenceCost;
        }
    }
    out.valid = true;
    return out;
}
} // namespace LateBrake::AIResearch
