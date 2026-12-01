#pragma once

#include "Racecraft/PhysicalRacePackAnalysis.h"
#include "Racecraft/PhysicalRacePassAnalysis.h"
#include "Racecraft/PhysicalRaceSessionHealth.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::racecraft::telemetry
{
enum class CoachTopic : std::uint8_t
{
    ClearTrack,
    FollowingGap,
    ClosingTraffic,
    SideBySide,
    ContactRisk,
    RoadEdge,
    ControlSmoothness,
    SensorQuality,
    PackTraffic,
    PassOpportunity
};

enum class CoachPriority : std::uint8_t
{
    Informational,
    Advisory,
    Important,
    Urgent
};

struct CoachSettings final
{
    double ClearTrackMinimumGapCm = 2000.0;
    double UrgentTimeToContactSeconds = 0.25;
    double ImportantTimeToContactSeconds = 0.60;
    double RoadEdgeWarningFraction = 0.80;
    double ClosingTrafficThresholdCmS = 350.0;
    double PassOpportunityGapCm = 1100.0;
    double PassOpportunityClosingCmS = 250.0;
    double SmoothnessSteeringDelta = 0.35;
    double MinimumConfidence = 0.88;
};

inline bool ValidCoachSettings(const CoachSettings& settings) noexcept
{
    return Finite(settings.ClearTrackMinimumGapCm) &&
        settings.ClearTrackMinimumGapCm > 0.0 &&
        Finite(settings.UrgentTimeToContactSeconds) &&
        settings.UrgentTimeToContactSeconds > 0.0 &&
        Finite(settings.ImportantTimeToContactSeconds) &&
        settings.ImportantTimeToContactSeconds >= settings.UrgentTimeToContactSeconds &&
        Finite(settings.RoadEdgeWarningFraction) &&
        settings.RoadEdgeWarningFraction > 0.0 &&
        settings.RoadEdgeWarningFraction <= 1.0 &&
        Finite(settings.ClosingTrafficThresholdCmS) &&
        settings.ClosingTrafficThresholdCmS >= 0.0 &&
        Finite(settings.PassOpportunityGapCm) &&
        settings.PassOpportunityGapCm > 0.0 &&
        Finite(settings.PassOpportunityClosingCmS) &&
        settings.PassOpportunityClosingCmS >= 0.0 &&
        Finite(settings.SmoothnessSteeringDelta) &&
        settings.SmoothnessSteeringDelta >= 0.0 &&
        Finite(settings.MinimumConfidence) &&
        settings.MinimumConfidence > 0.0 && settings.MinimumConfidence <= 1.0;
}

struct CoachCue final
{
    CoachTopic Topic = CoachTopic::ClearTrack;
    CoachPriority Priority = CoachPriority::Informational;
    int SubjectSlot = -1;
    int OtherSlot = -1;
    std::uint64_t SubjectActor = 0;
    std::uint64_t OtherActor = 0;
    double GapCm = 0.0;
    double ClosingSpeedCmS = 0.0;
    double TimeToContactSeconds = std::numeric_limits<double>::infinity();
    double RoadEdgeFraction = 0.0;
    double Confidence = 0.0;
    bool SuggestedThrottleChange = false;
    bool SuggestedBrakeChange = false;
    bool SuggestedSteeringChange = false;
    bool OfficialPenaltySuggested = false;
    bool Valid = false;
};

struct DriverCoachSnapshot final
{
    int SubjectSlot = -1;
    std::uint64_t SubjectActor = 0;
    std::array<CoachCue, PairCount + 6> Cues{};
    int CueCount = 0;
    CoachPriority HighestPriority = CoachPriority::Informational;
    int NearestTrafficSlot = -1;
    double NearestTrafficDistanceCm = std::numeric_limits<double>::infinity();
    int PackSize = 1;
    double SubjectSpeedCmS = 0.0;
    double SubjectConfidence = 0.0;
    bool ReadOnlyAdvice = true;
    bool Valid = false;
};

inline CoachPriority PriorityForTtc(double ttc,
                                    const CoachSettings& settings) noexcept
{
    if (!Finite(ttc))
    {
        return CoachPriority::Advisory;
    }
    if (ttc <= settings.UrgentTimeToContactSeconds)
    {
        return CoachPriority::Urgent;
    }
    if (ttc <= settings.ImportantTimeToContactSeconds)
    {
        return CoachPriority::Important;
    }
    return CoachPriority::Advisory;
}

inline void AddCoachCue(DriverCoachSnapshot& snapshot,
                        const CoachCue& cue) noexcept
{
    if (!cue.Valid || snapshot.CueCount >= static_cast<int>(snapshot.Cues.size()))
    {
        return;
    }
    snapshot.Cues[static_cast<std::size_t>(snapshot.CueCount++)] = cue;
    if (static_cast<int>(cue.Priority) > static_cast<int>(snapshot.HighestPriority))
    {
        snapshot.HighestPriority = cue.Priority;
    }
}

inline DriverCoachSnapshot BuildDriverCoachSnapshot(
    const ReviewedFrame& frame,
    int subjectSlot,
    const PackSettings& packSettings = {},
    const CoachSettings& coachSettings = {}) noexcept
{
    DriverCoachSnapshot out;
    if (!frame.Valid || subjectSlot < 0 || subjectSlot >= FleetSize ||
        !ValidPackSettings(packSettings) || !ValidCoachSettings(coachSettings))
    {
        return out;
    }
    const auto& subject = frame.Source.Cars[static_cast<std::size_t>(subjectSlot)];
    out.SubjectSlot = subjectSlot;
    out.SubjectActor = subject.Identity.Actor;
    out.SubjectSpeedCmS = frame.SpeedsCmS[static_cast<std::size_t>(subjectSlot)];
    out.SubjectConfidence = subject.SensorConfidence;
    const auto packs = AnalyzePackSnapshot(frame, packSettings);
    if (!packs.Valid)
    {
        return {};
    }
    const int groupIndex = packs.GroupForSlot[static_cast<std::size_t>(subjectSlot)];
    if (groupIndex >= 0)
    {
        out.PackSize = packs.Groups[static_cast<std::size_t>(groupIndex)].Count;
    }
    bool foundTraffic = false;
    for (int otherSlot = 0; otherSlot < FleetSize; ++otherSlot)
    {
        if (otherSlot == subjectSlot)
        {
            continue;
        }
        const int pairIndex = PairIndex(subjectSlot, otherSlot);
        if (pairIndex < 0)
        {
            continue;
        }
        const auto& pair = frame.Pairs[static_cast<std::size_t>(pairIndex)];
        const auto& other = frame.Source.Cars[static_cast<std::size_t>(otherSlot)];
        if (!pair.Valid)
        {
            continue;
        }
        if (pair.CenterDistanceCm < out.NearestTrafficDistanceCm)
        {
            out.NearestTrafficDistanceCm = pair.CenterDistanceCm;
            out.NearestTrafficSlot = otherSlot;
        }
        foundTraffic = true;
        CoachCue cue;
        cue.SubjectSlot = subjectSlot;
        cue.OtherSlot = otherSlot;
        cue.SubjectActor = subject.Identity.Actor;
        cue.OtherActor = other.Identity.Actor;
        cue.GapCm = pair.CenterDistanceCm;
        cue.ClosingSpeedCmS = pair.ClosingSpeedCmS;
        cue.TimeToContactSeconds = pair.TimeToContactSeconds;
        cue.Confidence = std::min(subject.SensorConfidence, other.SensorConfidence);
        if (pair.Overlapping || pair.PredictedContact)
        {
            cue.Topic = CoachTopic::ContactRisk;
            cue.Priority = pair.Overlapping ? CoachPriority::Urgent :
                PriorityForTtc(pair.TimeToContactSeconds, coachSettings);
        }
        else if (pair.SideBySide)
        {
            cue.Topic = CoachTopic::SideBySide;
            cue.Priority = CoachPriority::Important;
        }
        else if (pair.FollowingGapWarning)
        {
            cue.Topic = CoachTopic::FollowingGap;
            cue.Priority = CoachPriority::Important;
        }
        else if (pair.ClosingSpeedCmS >= coachSettings.ClosingTrafficThresholdCmS &&
                 pair.CenterDistanceCm <= coachSettings.PassOpportunityGapCm)
        {
            cue.Topic = pair.ClosingSpeedCmS >= coachSettings.PassOpportunityClosingCmS ?
                CoachTopic::PassOpportunity : CoachTopic::ClosingTraffic;
            cue.Priority = CoachPriority::Advisory;
        }
        else
        {
            continue;
        }
        cue.Valid = cue.SubjectActor != 0 && cue.OtherActor != 0 &&
            Finite(cue.GapCm) && Finite(cue.ClosingSpeedCmS) &&
            Finite(cue.Confidence) && !cue.SuggestedThrottleChange &&
            !cue.SuggestedBrakeChange && !cue.SuggestedSteeringChange &&
            !cue.OfficialPenaltySuggested;
        AddCoachCue(out, cue);
    }
    const double edgeFraction = std::abs(subject.TrackLateralOffsetCm) /
        std::max(Epsilon, 2000.0);
    if (edgeFraction >= coachSettings.RoadEdgeWarningFraction)
    {
        CoachCue cue;
        cue.Topic = CoachTopic::RoadEdge;
        cue.Priority = edgeFraction >= 0.95 ?
            CoachPriority::Important : CoachPriority::Advisory;
        cue.SubjectSlot = subjectSlot;
        cue.SubjectActor = subject.Identity.Actor;
        cue.RoadEdgeFraction = edgeFraction;
        cue.Confidence = subject.SensorConfidence;
        cue.Valid = Finite(edgeFraction) && cue.SubjectActor != 0;
        AddCoachCue(out, cue);
    }
    if (subject.SensorConfidence < coachSettings.MinimumConfidence)
    {
        CoachCue cue;
        cue.Topic = CoachTopic::SensorQuality;
        cue.Priority = CoachPriority::Important;
        cue.SubjectSlot = subjectSlot;
        cue.SubjectActor = subject.Identity.Actor;
        cue.Confidence = subject.SensorConfidence;
        cue.Valid = cue.SubjectActor != 0 && Finite(cue.Confidence);
        AddCoachCue(out, cue);
    }
    if (out.PackSize >= 3)
    {
        CoachCue cue;
        cue.Topic = CoachTopic::PackTraffic;
        cue.Priority = out.PackSize >= 5 ? CoachPriority::Important : CoachPriority::Advisory;
        cue.SubjectSlot = subjectSlot;
        cue.SubjectActor = subject.Identity.Actor;
        cue.Confidence = subject.SensorConfidence;
        cue.Valid = cue.SubjectActor != 0;
        AddCoachCue(out, cue);
    }
    if (!foundTraffic || out.NearestTrafficDistanceCm >= coachSettings.ClearTrackMinimumGapCm)
    {
        CoachCue cue;
        cue.Topic = CoachTopic::ClearTrack;
        cue.Priority = CoachPriority::Informational;
        cue.SubjectSlot = subjectSlot;
        cue.SubjectActor = subject.Identity.Actor;
        cue.GapCm = out.NearestTrafficDistanceCm;
        cue.Confidence = subject.SensorConfidence;
        cue.Valid = cue.SubjectActor != 0 && Finite(cue.Confidence);
        AddCoachCue(out, cue);
    }
    out.ReadOnlyAdvice = true;
    for (int index = 0; index < out.CueCount; ++index)
    {
        const auto& cue = out.Cues[static_cast<std::size_t>(index)];
        out.ReadOnlyAdvice = out.ReadOnlyAdvice &&
            !cue.SuggestedThrottleChange && !cue.SuggestedBrakeChange &&
            !cue.SuggestedSteeringChange && !cue.OfficialPenaltySuggested;
    }
    // A source-qualified snapshot is still valid when nearby traffic is
    // stable enough that no advisory is warranted. Requiring at least one
    // cue incorrectly made calm two-car proximity invalidate the entire
    // session review.
    out.Valid = out.SubjectActor != 0 &&
        Finite(out.SubjectSpeedCmS) && Finite(out.SubjectConfidence) &&
        Finite(out.NearestTrafficDistanceCm) && out.ReadOnlyAdvice;
    return out;
}

} // namespace latebrake::racecraft::telemetry
