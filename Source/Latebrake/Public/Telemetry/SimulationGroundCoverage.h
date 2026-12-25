#pragma once

#include "Vehicles/ChassisContactReadout.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace latebrake
{
// Read-only HUD evidence, not race clock, tire-load, grading or controls.
// Summaries describe the last 16 *completed* quarter-second race-clock
// bins. Transition intervals and missing observations are not guessed.
inline constexpr double GroundCoverageBinSeconds = 0.25;
inline constexpr int GroundCoverageWindowBins = 16;
inline constexpr double GroundCoverageWindowSeconds =
    GroundCoverageBinSeconds * GroundCoverageWindowBins;
inline constexpr double GroundCoverageMaximumGapSeconds = 0.10;
inline constexpr double GroundCoverageMaximumClockSeconds = 24.0 * 60.0 * 60.0;
inline constexpr double GroundCoverageMinimumObservedSeconds = 1.0;

struct GroundCoverageSummary final
{
    bool HasCoverage = false;
    double FullSeconds = 0.0;
    double PartialSeconds = 0.0;
    double UnsupportedSeconds = 0.0;
    double ObservedSeconds = 0.0;
};

class SimulationGroundCoverage final
{
public:
    void Reset() noexcept
    {
        Bins = {};
        HaveAnchor = false;
        PreviousSeconds = 0.0;
        PreviousBin = -1;
        PreviousStatus = ChassisContactStatus::Unavailable;
    }

    void Observe(double raceSeconds, const ChassisContactReadout& contact,
                 bool eligible) noexcept
    {
        if (!eligible || !std::isfinite(raceSeconds) || raceSeconds < 0.0 ||
            raceSeconds > GroundCoverageMaximumClockSeconds)
        {
            Reset();
            return;
        }

        const int currentBin = Index(raceSeconds);
        const auto status = CertifiedStatus(contact);
        if (HaveAnchor && raceSeconds == PreviousSeconds)
        {
            // A second draw at an identical clock can't certify time. A
            // conflicting contact reading cannot anchor a future interval.
            if (status != PreviousStatus)
                PreviousStatus = ChassisContactStatus::Unavailable;
            return;
        }

        if (HaveAnchor && raceSeconds < PreviousSeconds)
            Reset();
        if (HaveAnchor)
        {
            const double dt = raceSeconds - PreviousSeconds;
            if (dt > 0.0 && dt <= GroundCoverageMaximumGapSeconds + 1.0e-9 &&
                status != ChassisContactStatus::Unavailable && status == PreviousStatus)
            {
                const int firstBin = Index(PreviousSeconds);
                Add(firstBin, PreviousSeconds, raceSeconds, status);
                // A qualified interval is shorter than one bin and can
                // straddle at most one boundary.
                if (firstBin != currentBin)
                    Add(currentBin, PreviousSeconds, raceSeconds, status);
            }
        }
        HaveAnchor = true;
        PreviousSeconds = raceSeconds;
        PreviousBin = currentBin;
        PreviousStatus = status;
    }

    GroundCoverageSummary Read() const noexcept
    {
        if (!HaveAnchor || PreviousStatus == ChassisContactStatus::Unavailable)
            return {};
        GroundCoverageSummary result;
        const int first = std::max(0, PreviousBin - GroundCoverageWindowBins);
        for (int index = first; index < PreviousBin; ++index)
        {
            const Bin& bin = Bins[Slot(index)];
            if (bin.Index != index)
                continue;
            result.FullSeconds += bin.FullSeconds;
            result.PartialSeconds += bin.PartialSeconds;
            result.UnsupportedSeconds += bin.UnsupportedSeconds;
        }
        result.ObservedSeconds =
            result.FullSeconds + result.PartialSeconds + result.UnsupportedSeconds;
        result.HasCoverage =
            result.ObservedSeconds + 1.0e-9 >= GroundCoverageMinimumObservedSeconds;
        return result;
    }

private:
    struct Bin final
    {
        int Index = -1;
        double FullSeconds = 0.0;
        double PartialSeconds = 0.0;
        double UnsupportedSeconds = 0.0;
    };
    // The current in-progress bin never evicts one of the 16 completed bins.
    static constexpr int RingSize = GroundCoverageWindowBins + 1;
    std::array<Bin, RingSize> Bins{};
    bool HaveAnchor = false;
    double PreviousSeconds = 0.0;
    int PreviousBin = -1;
    ChassisContactStatus PreviousStatus = ChassisContactStatus::Unavailable;

    static int Index(double seconds) noexcept
    {
        return static_cast<int>(seconds / GroundCoverageBinSeconds);
    }

    static unsigned Slot(int index) noexcept
    {
        return static_cast<unsigned>(index % RingSize);
    }

    static ChassisContactStatus CertifiedStatus(const ChassisContactReadout& probe) noexcept
    {
        if (!probe.Live || probe.QualifiedProbes < 0 || probe.QualifiedProbes > 4)
            return ChassisContactStatus::Unavailable;
        constexpr int scales[] = {0, 0, 45, 75, 100};
        if (probe.DriveTractionPercent != scales[probe.QualifiedProbes])
            return ChassisContactStatus::Unavailable;
        const auto expected = probe.QualifiedProbes == 4 ? ChassisContactStatus::Full :
            probe.QualifiedProbes >= 2 ? ChassisContactStatus::Partial :
            ChassisContactStatus::Airborne;
        return probe.Status == expected ? expected : ChassisContactStatus::Unavailable;
    }

    void Add(int index, double from, double to, ChassisContactStatus status) noexcept
    {
        const double lo = index * GroundCoverageBinSeconds;
        const double hi = lo + GroundCoverageBinSeconds;
        const double overlap = std::min(to, hi) - std::max(from, lo);
        if (overlap <= 0.0)
            return;
        Bin& bin = Bins[Slot(index)];
        if (bin.Index != index)
            bin = {index, 0.0, 0.0, 0.0};
        if (status == ChassisContactStatus::Full)
            bin.FullSeconds += overlap;
        else if (status == ChassisContactStatus::Partial)
            bin.PartialSeconds += overlap;
        else
            bin.UnsupportedSeconds += overlap;
    }
};
} // namespace latebrake
