#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>

namespace latebrake::studio {

inline constexpr std::size_t CarCount = 6;
inline constexpr std::size_t MaximumSamples = 480;
inline constexpr std::size_t MaximumClips = 64;
inline constexpr std::size_t MaximumBookmarks = 128;
inline constexpr std::size_t MaximumEvents = 1024;
inline constexpr std::size_t MaximumTextBytes = 96;
inline constexpr double MaximumSeconds = 86400.0;
inline constexpr double MaximumPositionCm = 1'000'000.0;
inline constexpr double MaximumSpeedCmps = 15'000.0;
inline constexpr double MaximumDeltaSeconds = 0.10;
inline constexpr double PositionErrorMarginCm = 175.0;
inline constexpr double TimeEpsilon = 1e-8;
inline constexpr double Pi = 3.141592653589793238462643383279502884;

struct Point final {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

inline bool Finite(double value) noexcept { return std::isfinite(value); }
inline bool Finite(Point p) noexcept {
    return Finite(p.x) && Finite(p.y) && Finite(p.z);
}
inline bool Bounded(Point p, double maximum) noexcept {
    return Finite(p) && std::abs(p.x) <= maximum &&
        std::abs(p.y) <= maximum && std::abs(p.z) <= maximum;
}
inline Point operator+(Point a, Point b) noexcept {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline Point operator-(Point a, Point b) noexcept {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Point operator*(Point p, double scalar) noexcept {
    return {p.x * scalar, p.y * scalar, p.z * scalar};
}
inline Point operator/(Point p, double scalar) noexcept {
    return p * (1.0 / scalar);
}
inline double SquaredDistance(Point a, Point b) noexcept {
    const Point d = a-b;
    return d.x*d.x + d.y*d.y + d.z*d.z;
}
inline double Length(Point p) noexcept {
    return std::hypot(std::hypot(p.x, p.y), p.z);
}
inline double Distance(Point a, Point b) noexcept {
    return Length(a-b);
}
inline double Dot(Point a, Point b) noexcept {
    return a.x*b.x + a.y*b.y + a.z*b.z;
}
inline double HorizontalCross(Point a, Point b) noexcept {
    return a.x*b.y - a.y*b.x;
}
inline double SpeedKmh(double cmps) noexcept { return cmps * 0.036; }
inline double WrapAngle(double radians) noexcept {
    return std::remainder(radians, 2.0*Pi);
}
inline double BlendHeading(double from, double to, double fraction) noexcept {
    return WrapAngle(from + fraction*WrapAngle(to-from));
}
inline double Clamp01(double x) noexcept { return std::clamp(x, 0.0, 1.0); }

struct CarSample final {
    std::uint64_t actor = 0;
    Point position{};
    Point velocity{};
    double headingRadians = 0.0;
    double steering = 0.0;
    double throttle = 0.0;
    double brake = 0.0;
    double roadConfidence = 0.0;
    bool physicalBodyObserved = false;
    bool roadContactObserved = false;
    bool engineClockRunning = false;
};

struct Frame final {
    std::uint64_t attempt = 0;
    std::uint64_t revision = 0;
    std::uint64_t sourceFrame = 0;
    double activeSeconds = 0.0;
    double deltaSeconds = 0.0;
    std::array<CarSample, CarCount> cars{};
    bool allSixActorsObserved = false;
    bool sourceOnly = true;
};

enum class Reject : std::uint8_t {
    None, InvalidFrame, InvalidChassis, DuplicateActor, ForeignAttempt,
    ForeignRevision, RosterMismatch, NonMonotonicClock, SequenceRollback,
    SourceGap, ImpossibleMotion, CapacityExceeded, IncompleteEvidence,
    DiscontinuousWindow, InvalidRange, InvalidAction, InsufficientEvidence,
    MalformedArchive, UnsupportedArchive, ChecksumMismatch
};

inline const char* RejectName(Reject reject) noexcept {
    switch(reject) {
    case Reject::None: return "none";
    case Reject::InvalidFrame: return "invalid-frame";
    case Reject::InvalidChassis: return "invalid-chassis";
    case Reject::DuplicateActor: return "duplicate-actor";
    case Reject::ForeignAttempt: return "foreign-attempt";
    case Reject::ForeignRevision: return "foreign-revision";
    case Reject::RosterMismatch: return "roster-mismatch";
    case Reject::NonMonotonicClock: return "nonmonotonic-clock";
    case Reject::SequenceRollback: return "sequence-rollback";
    case Reject::SourceGap: return "source-gap";
    case Reject::ImpossibleMotion: return "impossible-motion";
    case Reject::CapacityExceeded: return "capacity-exceeded";
    case Reject::IncompleteEvidence: return "incomplete-evidence";
    case Reject::DiscontinuousWindow: return "discontinuous-window";
    case Reject::InvalidRange: return "invalid-range";
    case Reject::InvalidAction: return "invalid-action";
    case Reject::InsufficientEvidence: return "insufficient-evidence";
    case Reject::MalformedArchive: return "malformed-archive";
    case Reject::UnsupportedArchive: return "unsupported-archive";
    case Reject::ChecksumMismatch: return "checksum-mismatch";
    }
    return "unknown";
}

inline bool ValidCar(const CarSample& car) noexcept {
    if(car.actor == 0 || !car.physicalBodyObserved ||
       !car.roadContactObserved || !car.engineClockRunning ||
       !Bounded(car.position, MaximumPositionCm) ||
       !Bounded(car.velocity, MaximumSpeedCmps) ||
       !Finite(car.headingRadians) || std::abs(car.headingRadians)>1000.0 ||
       !Finite(car.steering) || std::abs(car.steering)>1.0 ||
       !Finite(car.throttle) || car.throttle<0.0 || car.throttle>1.0 ||
       !Finite(car.brake) || car.brake<0.0 || car.brake>1.0 ||
       !Finite(car.roadConfidence) || car.roadConfidence<0.8 ||
       car.roadConfidence>1.0)
       return false;
    const double speed = Length(car.velocity);
    return Finite(speed) && speed<=MaximumSpeedCmps;
}

inline Reject ValidateFrame(const Frame& frame) noexcept {
    if(frame.attempt==0 || frame.revision==0 || frame.sourceFrame==0 ||
       !frame.allSixActorsObserved || !frame.sourceOnly ||
       !Finite(frame.activeSeconds) || frame.activeSeconds<=0.0 ||
       frame.activeSeconds>MaximumSeconds ||
       !Finite(frame.deltaSeconds) || frame.deltaSeconds<=0.0 ||
       frame.deltaSeconds>MaximumDeltaSeconds ||
       frame.deltaSeconds>frame.activeSeconds+TimeEpsilon)
        return Reject::InvalidFrame;
    for(std::size_t i=0; i<CarCount; ++i) {
        if(!ValidCar(frame.cars[i])) return Reject::InvalidChassis;
        for(std::size_t j=0; j<i; ++j) {
            if(frame.cars[i].actor == frame.cars[j].actor)
                return Reject::DuplicateActor;
        }
    }
    return Reject::None;
}

inline bool SameRoster(const Frame& a, const Frame& b) noexcept {
    for(std::size_t i=0; i<CarCount; ++i)
        if(a.cars[i].actor != b.cars[i].actor) return false;
    return true;
}

inline Reject ValidateTransition(const Frame& a, const Frame& b) noexcept {
    if(b.attempt!=a.attempt) return Reject::ForeignAttempt;
    if(b.revision!=a.revision) return Reject::ForeignRevision;
    if(!SameRoster(a,b)) return Reject::RosterMismatch;
    if(b.sourceFrame<=a.sourceFrame) return Reject::SequenceRollback;
    if(b.sourceFrame-a.sourceFrame>8u) return Reject::SourceGap;
    const double dt = b.activeSeconds-a.activeSeconds;
    if(!Finite(dt) || dt<=TimeEpsilon || dt>MaximumDeltaSeconds ||
       std::abs(dt-b.deltaSeconds)>0.02)
        return Reject::NonMonotonicClock;
    for(std::size_t i=0; i<CarCount; ++i) {
        const auto& x=a.cars[i];
        const auto& y=b.cars[i];
        const double observed=Distance(x.position,y.position);
        const double bound=dt*std::max(Length(x.velocity),Length(y.velocity))+
            PositionErrorMarginCm;
        if(!Finite(observed) || !Finite(bound) || observed>bound)
            return Reject::ImpossibleMotion;
    }
    return Reject::None;
}

struct TimeRange final {
    double start = 0.0;
    double end = 0.0;
    bool Valid() const noexcept {
        return Finite(start) && Finite(end) &&
            start>=0.0 && end>start && end<=MaximumSeconds;
    }
    double Duration() const noexcept { return Valid() ? end-start : 0.0; }
    bool Contains(double value) const noexcept {
        return Valid() && Finite(value) && value>=start && value<=end;
    }
    bool Overlaps(TimeRange other) const noexcept {
        return Valid() && other.Valid() &&
            start<=other.end && other.start<=end;
    }
};

inline std::optional<TimeRange> Intersect(TimeRange a, TimeRange b) noexcept {
    if(!a.Valid() || !b.Valid()) return std::nullopt;
    TimeRange result{std::max(a.start,b.start),std::min(a.end,b.end)};
    return result.Valid() ? std::optional<TimeRange>{result}:std::nullopt;
}

inline bool ValidSlot(int slot) noexcept {
    return slot>=0 && slot<static_cast<int>(CarCount);
}

struct Observation final {
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    double seconds=0.0;
    std::uint64_t lowerFrame=0;
    std::uint64_t upperFrame=0;
    std::array<CarSample,CarCount> cars{};
    bool valid=false;
    bool authoritative=false;
    bool collisionEvaluated=false;
};

inline bool ValidObservation(const Observation& sample) noexcept {
    if(!sample.valid || sample.authoritative || sample.collisionEvaluated ||
       sample.attempt==0 || sample.revision==0 ||
       sample.lowerFrame==0 || sample.upperFrame<sample.lowerFrame ||
       !Finite(sample.seconds) || sample.seconds<=0.0 ||
       sample.seconds>MaximumSeconds)
        return false;
    for(std::size_t i=0;i<CarCount;++i) {
        if(!ValidCar(sample.cars[i])) return false;
        for(std::size_t j=0;j<i;++j)
            if(sample.cars[i].actor==sample.cars[j].actor) return false;
    }
    return true;
}

} // namespace latebrake::studio
