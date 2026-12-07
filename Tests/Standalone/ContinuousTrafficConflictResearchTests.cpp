#include "AI/ContinuousTrafficConflictResearch.h"
#include <cstdio>
#include <cstdlib>
#include <random>

using namespace LateBrake::AIResearch;
#define REQUIRE(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); std::abort(); } } while (false)

static TrafficBody Body(std::uint64_t id, double x, double y, double vx = 0.0,
                        double vy = 0.0, double ax = 0.0, double ay = 0.0) {
    return {id, {x, vx, ax, 2.0}, {y, vy, ay, 1.0}};
}
static bool Near(double a, double b) { return std::abs(a-b) < 1e-6; }
static bool Overlap(const TrafficAxis& a, const TrafficAxis& b, double t, double padding) {
    const double displacement = b.position-a.position + (b.velocity-a.velocity)*t +
        0.5*(b.acceleration-a.acceleration)*t*t;
    const double radius = a.halfExtent+b.halfExtent+padding+a.positionError+b.positionError +
        (a.velocityError+b.velocityError)*t + 0.5*(a.accelerationError+b.accelerationError)*t*t;
    return std::abs(displacement) <= radius;
}
int main() {
    const auto self = Body(1, 0, 0);
    auto other = Body(2, 10, 0, -10);
    auto result = PredictTrafficConflict(self, other, 2);
    REQUIRE(result.valid && result.possible && Near(result.firstSeconds, .6) && Near(result.lastSeconds, 1.4));
    REQUIRE(!PredictTrafficConflict(self, Body(2, 10, 3, -10), 2).possible);
    REQUIRE(PredictTrafficConflict(self, Body(2, 4, 2), 0).possible);
    REQUIRE(!PredictTrafficConflict(self, Body(2, 4.001, 0), 0).possible);
    // A 0.2 ms overlap lies between typical 50 ms forecast samples.
    auto narrow = Body(2, 5, 0, -200);
    narrow.longitudinal.halfExtent = .01;
    auto tinySelf = self; tinySelf.longitudinal.halfExtent = .01;
    auto tiny = PredictTrafficConflict(tinySelf, narrow, .1);
    REQUIRE(tiny.possible && Near(tiny.firstSeconds, .0249) && Near(tiny.lastSeconds, .0251));
    // Tangency, two separated longitudinal intervals, and disjoint axis windows.
    result = PredictTrafficConflict(self, Body(2, 5, 0, -2, 0, 2), 2);
    REQUIRE(result.possible);
    REQUIRE(result.firstSeconds < 1.000001 && result.lastSeconds > .999999);
    REQUIRE(result.lastSeconds-result.firstSeconds < .001);
    result = PredictTrafficConflict(self, Body(2, 10, 0, -16, 0, 8), 4);
    REQUIRE(result.possible && Near(result.firstSeconds, 2-std::sqrt(2.5)) && Near(result.lastSeconds, 2+std::sqrt(2.5)));
    REQUIRE(!PredictTrafficConflict(self, Body(2, 10, 10, -10, -2), 5).possible);
    auto uncertain = Body(2, 0, 4); uncertain.lateral.velocityError = 1;
    result = PredictTrafficConflict(self, uncertain, 3);
    REQUIRE(result.possible && Near(result.firstSeconds, 2));
    REQUIRE(!PredictTrafficConflict(self, uncertain, 1).possible);
    REQUIRE(!PredictTrafficConflict(self, self, 2).valid);
    REQUIRE(!PredictTrafficConflict(self, other, -1).valid);
    REQUIRE(!PredictTrafficConflict(self, other, 6).valid);
    REQUIRE(!PredictTrafficConflict(self, other, 2, -1).valid);
    other.lateral.position = std::numeric_limits<double>::quiet_NaN();
    REQUIRE(!PredictTrafficConflict(self, other, 2).valid);

    std::array<TrafficCandidate, MaximumTrafficCandidates> candidates{};
    candidates[0] = {Body(1, 0, 0, 10), 0};
    candidates[1] = {Body(1, 0, 0, 10, 0, 0, 8), 5};
    candidates[2] = {Body(1, 0, 0, 10, 0, 0, -8), 5};
    TrafficRoster roster{}; roster.count = 1; roster.complete = true;
    roster.opponents[0] = Body(2, 16, 0);
    auto review = ReviewTrafficCandidates(candidates, 3, roster, 2);
    REQUIRE(review.valid && review.hasClearCandidate && review.selected == 1);
    REQUIRE(!review.candidates[0].clear && review.candidates[0].firstActor == 2);
    REQUIRE(review.candidates[1].clear && review.candidates[2].clear);
    roster.opponents[0] = Body(2, 0, 0);
    review = ReviewTrafficCandidates(candidates, 3, roster, 2);
    REQUIRE(review.valid && !review.hasClearCandidate);
    roster.complete = false;
    REQUIRE(!ReviewTrafficCandidates(candidates, 3, roster, 2).valid);
    roster.complete = true; roster.count = 2; roster.opponents[1] = roster.opponents[0];
    REQUIRE(!ReviewTrafficCandidates(candidates, 3, roster, 2).valid);
    roster.count = 0; candidates[1].self.longitudinal.velocity = 11;
    REQUIRE(!ReviewTrafficCandidates(candidates, 3, roster, 2).valid);

    std::mt19937_64 rng(75123);
    std::uniform_real_distribution<double> pos(-30,30), vel(-30,30), acc(-15,15), err(0,2);
    std::size_t sampledHits = 0;
    for (int n = 0; n < 12000; ++n) {
        const auto randomBody = [&](std::uint64_t id) {
            const double x = pos(rng), y = pos(rng);
            const double vx = vel(rng), vy = vel(rng);
            const double ax = acc(rng), ay = acc(rng);
            return Body(id,x,y,vx,vy,ax,ay);
        };
        auto a = randomBody(1);
        auto b = randomBody(2);
        a.longitudinal.velocityError = err(rng); b.lateral.accelerationError = err(rng);
        auto p = PredictTrafficConflict(a,b,3,.25);
        auto q = PredictTrafficConflict(b,a,3,.25);
        REQUIRE(p.valid && q.valid && p.possible == q.possible);
        if (p.possible) {
            REQUIRE(Near(p.firstSeconds,q.firstSeconds) && Near(p.lastSeconds,q.lastSeconds));
            REQUIRE(p.firstSeconds >= 0 && p.lastSeconds <= 3 && p.firstSeconds <= p.lastSeconds);
        }
        for (int i=0; i<=300; ++i) {
            const double t = i*.01;
            if (Overlap(a.longitudinal,b.longitudinal,t,.25) && Overlap(a.lateral,b.lateral,t,.25)) {
                ++sampledHits;
                REQUIRE(p.possible && p.firstSeconds <= t+1e-8 && p.lastSeconds >= t-1e-8);
            }
        }
        auto padded = PredictTrafficConflict(a,b,3,1.0);
        if (p.possible) REQUIRE(padded.possible && padded.firstSeconds <= p.firstSeconds+1e-8 && padded.lastSeconds >= p.lastSeconds-1e-8);
    }
    std::printf("PASS: 12000 randomized pairs; %zu independent sampled overlap witnesses; analytic and fleet cases\n", sampledHits);
}
