#include "Racing/MeasuredLapDebrief.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
bool Close(double a, double b) noexcept
{
    return std::isfinite(a) && std::isfinite(b) &&
        std::abs(a - b) <= MeasuredLapTolerance;
}

int Sign(double value) noexcept
{
    if (value > MeasuredLapTolerance)
        return 1;
    if (value < -MeasuredLapTolerance)
        return -1;
    return 0;
}

bool HeaderIsAdmissible(const MeasuredLapComparison& receipt) noexcept
{
    return receipt.LapNumber > receipt.ReferenceLapNumber &&
        receipt.ReferenceLapNumber > 0 && receipt.GateCount > 0 &&
        receipt.GateCount <= MeasuredLapMaxGates &&
        ValidMeasuredLapClock(receipt.LapSeconds) &&
        ValidMeasuredLapClock(receipt.ReferenceLapSeconds) &&
        Close(receipt.DeltaSeconds, receipt.LapSeconds - receipt.ReferenceLapSeconds) &&
        std::isfinite(receipt.IncludedFeeSeconds) &&
        receipt.IncludedFeeSeconds >= 0 &&
        receipt.IncludedFeeSeconds <= receipt.LapSeconds;
}

struct ClockState
{
    double Actual = 0.0;
    double Reference = 0.0;
    double Fee = 0.0;
};

bool GateIsAdmissible(const MeasuredLapComparison& receipt,
    const MeasuredGateComparison& gate, int index, ClockState previous) noexcept
{
    if (!gate.Valid || gate.LapNumber != receipt.LapNumber ||
        gate.ReferenceLapNumber != receipt.ReferenceLapNumber || gate.GateIndex != index)
        return false;

    const MeasuredLapGate actual{gate.ActualCumulativeSeconds, gate.CumulativeFeeSeconds};
    const MeasuredLapGate reference{gate.ReferenceCumulativeSeconds, 0.0};
    if (!ValidMeasuredLapGate(actual, {previous.Actual, previous.Fee}) ||
        !ValidMeasuredLapGate(reference, {previous.Reference, 0.0}))
        return false;

    const double actualSector = actual.CumulativeSeconds - previous.Actual;
    const double referenceSector = reference.CumulativeSeconds - previous.Reference;
    const double feeDelta = actual.CumulativeFeeSeconds - previous.Fee;
    return Close(gate.ActualSectorSeconds, actualSector) &&
        Close(gate.ReferenceSectorSeconds, referenceSector) &&
        Close(gate.SectorDeltaSeconds, actualSector - referenceSector) &&
        Close(gate.CumulativeDeltaSeconds,
            actual.CumulativeSeconds - reference.CumulativeSeconds) &&
        std::isfinite(gate.IncludedFeeSeconds) && gate.IncludedFeeSeconds >= 0.0 &&
        Close(gate.IncludedFeeSeconds, std::min(actualSector, feeDelta));
}

struct GateExtrema
{
    int Faster = 0;
    int Slower = 0;
    int Matched = 0;
    int LargestLossGate = -1;
    int LargestGainGate = -1;
    double LargestLoss = 0.0;
    double LargestGain = 0.0;

    void Add(int index, double delta) noexcept
    {
        switch (Sign(delta))
        {
        case 1:
            ++Slower;
            if (delta > LargestLoss)
            {
                LargestLoss = delta;
                LargestLossGate = index;
            }
            break;
        case -1:
            ++Faster;
            if (-delta > LargestGain)
            {
                LargestGain = -delta;
                LargestGainGate = index;
            }
            break;
        default:
            ++Matched;
        }
    }

    bool Matches(const MeasuredLapComparison& receipt) const noexcept
    {
        return Faster == receipt.FasterGates && Slower == receipt.SlowerGates &&
            Matched == receipt.MatchedGates && LargestLossGate == receipt.LargestLossGate &&
            LargestGainGate == receipt.LargestGainGate &&
            Close(LargestLoss, receipt.LargestLossSeconds) &&
            Close(LargestGain, receipt.LargestGainSeconds);
    }
};

// Max/min contiguous swing from extrema of the preceding prefix. Every
// gate appears once; a tie prefers the shorter window, then the earlier one.
class SwingTracker
{
public:
    void Observe(int index, double cumulative) noexcept
    {
        Consider(Loss, MinimumIndex + 1, index, cumulative - Minimum, true);
        Consider(Gain, MaximumIndex + 1, index, cumulative - Maximum, false);
        // Latest exactly equal prefix yields the shortest candidate window.
        if (cumulative <= Minimum)
        {
            Minimum = cumulative;
            MinimumIndex = index;
        }
        if (cumulative >= Maximum)
        {
            Maximum = cumulative;
            MaximumIndex = index;
        }
    }

    LapDebriefWindow Loss{};
    LapDebriefWindow Gain{};

private:
    static void Consider(LapDebriefWindow& old, int first, int last,
        double delta, bool loss) noexcept
    {
        if (Sign(delta) != (loss ? 1 : -1))
            return;
        const double strength = std::abs(delta);
        const double prior = std::abs(old.DeltaSeconds);
        const int size = last - first;
        const int oldSize = old.LastGate - old.FirstGate;
        if (old.FirstGate < 0 || strength > prior ||
            (strength == prior && (size < oldSize ||
                (size == oldSize && first < old.FirstGate))))
            old = {first, last, delta};
    }

    double Minimum = 0.0;
    double Maximum = 0.0;
    int MinimumIndex = -1;
    int MaximumIndex = -1;
};

class LeadTracker
{
public:
    void Observe(int index, double cumulative) noexcept
    {
        const int next = Sign(cumulative);
        if (next == 0)
            return; // A tied gate cannot itself establish a lead.
        if (Previous != 0 && next != Previous)
        {
            ++Changes;
            LastGate = index;
        }
        Previous = next;
    }

    int Changes = 0;
    int LastGate = -1;

private:
    int Previous = 0;
};
} // namespace

LapDebrief BuildMeasuredLapDebrief(const MeasuredLapComparison& receipt) noexcept
{
    if (!receipt.Valid)
        return {};
    LapDebrief bad{};
    bad.Status = LapDebriefStatus::InconsistentReceipt;
    if (!HeaderIsAdmissible(receipt))
        return bad;

    ClockState previous;
    GateExtrema extrema;
    SwingTracker swing;
    LeadTracker lead;
    LapDebrief view;
    double previousAdjusted = 0.0;
    for (int index = 0; index < receipt.GateCount; ++index)
    {
        const auto i = static_cast<std::size_t>(index);
        const auto& gate = receipt.Rows[i];
        if (!GateIsAdmissible(receipt, gate, index, previous))
            return bad;

        const double charged = gate.CumulativeFeeSeconds - previous.Fee;
        const double adjusted = gate.ActualCumulativeSeconds -
            gate.ReferenceCumulativeSeconds - gate.CumulativeFeeSeconds;
        view.Gates[i] = {charged, adjusted - previousAdjusted, adjusted};
        if (charged > 0.0)
            ++view.FeeAffectedGates;
        extrema.Add(index, gate.SectorDeltaSeconds);
        swing.Observe(index, adjusted);
        lead.Observe(index, adjusted);
        previous = {gate.ActualCumulativeSeconds,
            gate.ReferenceCumulativeSeconds, gate.CumulativeFeeSeconds};
        previousAdjusted = adjusted;
    }

    if (!extrema.Matches(receipt) || !Close(receipt.LapSeconds, previous.Actual) ||
        !Close(receipt.ReferenceLapSeconds, previous.Reference) ||
        !Close(receipt.IncludedFeeSeconds, previous.Fee) ||
        !Close(receipt.DeltaSeconds - receipt.IncludedFeeSeconds, previousAdjusted))
        return bad;

    view.Status = LapDebriefStatus::Complete;
    view.GateCount = receipt.GateCount;
    view.OfficialMeasuredDelta = receipt.DeltaSeconds;
    view.IncludedFeeSeconds = previous.Fee;
    view.ExcludingFeeDelta = previousAdjusted;
    view.StrongestLoss = swing.Loss;
    view.StrongestGain = swing.Gain;
    view.LeadChanges = lead.Changes;
    view.LastLeadChangeGate = lead.LastGate;
    return view;
}
} // namespace latebrake
