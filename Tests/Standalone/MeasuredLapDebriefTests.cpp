#include "Racing/MeasuredLapDebrief.h"

#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

using namespace latebrake;

MeasuredLapComparison Receipt(const std::vector<double>& actual,
    const std::vector<double>& reference, const std::vector<double>& charged)
{
    MeasuredLapTrace a{}, b{};
    a.LapNumber = 3;
    b.LapNumber = 2;
    a.GateCount = b.GateCount = static_cast<int>(actual.size());
    a.Complete = b.Complete = a.AllGatesActivelyTimed = b.AllGatesActivelyTimed = true;
    double sumA = 0, sumB = 0, fees = 0;
    for (std::size_t i = 0; i < actual.size(); ++i)
    {
        sumA += actual[i];
        sumB += reference[i];
        fees += charged[i];
        a.Gates[i] = {sumA, fees};
        b.Gates[i] = {sumB, 0};
    }
    a.FeeFree = fees == 0;
    b.FeeFree = true;
    a.LapSeconds = sumA;
    b.LapSeconds = sumB;
    return CompareMeasuredLaps(a, b);
}

void Window(const LapDebriefWindow& w, int a, int b, double d)
{
    assert(w.FirstGate == a && w.LastGate == b && w.DeltaSeconds == d);
}

void BruteForce(const std::vector<double>& delta, bool loss, const LapDebriefWindow& observed)
{
    LapDebriefWindow expected{};
    for (int a = 0; a < static_cast<int>(delta.size()); ++a)
    {
        double total = 0;
        for (int b = a; b < static_cast<int>(delta.size()); ++b)
        {
            total += delta[static_cast<std::size_t>(b)];
            if ((loss && total <= 0) || (!loss && total >= 0))
                continue;
            const double strength = std::abs(total);
            const double best = std::abs(expected.DeltaSeconds);
            const int width = b - a;
            const int priorWidth = expected.LastGate - expected.FirstGate;
            if (expected.FirstGate < 0 || strength > best ||
                (strength == best && (width < priorWidth ||
                    (width == priorWidth && a < expected.FirstGate))))
                expected = {a, b, total};
        }
    }
    Window(observed, expected.FirstGate, expected.LastGate, expected.DeltaSeconds);
}

int main()
{
    assert(BuildMeasuredLapDebrief({}).Status == LapDebriefStatus::Unavailable);
    const auto base = Receipt({11, 13, 8, 8, 11}, {10, 10, 10, 10, 10}, {0, 1, 0, 0, 0});
    assert(base.Valid);
    const auto v = BuildMeasuredLapDebrief(base);
    assert(v.Status == LapDebriefStatus::Complete && v.GateCount == 5);
    assert(v.FeeAffectedGates == 1 && v.IncludedFeeSeconds == 1);
    assert(v.OfficialMeasuredDelta == 1 && v.ExcludingFeeDelta == 0);
    assert(v.Gates[1].IncludedFeeSeconds == 1 && v.Gates[1].ExcludingFeeSectorDelta == 2);
    assert(v.Gates[3].ExcludingFeeCumulativeDelta == -1);
    assert(v.LeadChanges == 1 && v.LastLeadChangeGate == 3);
    Window(v.StrongestLoss, 0, 1, 3);
    Window(v.StrongestGain, 2, 3, -4);
    const auto allTied = BuildMeasuredLapDebrief(Receipt({12, 10}, {10, 10}, {2, 0}));
    Window(allTied.StrongestLoss, -1, -1, 0);
    Window(allTied.StrongestGain, -1, -1, 0);
    assert(allTied.LeadChanges == 0 && allTied.LastLeadChangeGate == -1);
    const auto tiedGap = BuildMeasuredLapDebrief(Receipt({11, 9, 9}, {10, 10, 10}, {0, 0, 0}));
    assert(tiedGap.LeadChanges == 1 && tiedGap.LastLeadChangeGate == 2);

    for (int mutation = 0; mutation < 12; ++mutation)
    {
        auto invalid = base;
        switch (mutation)
        {
        case 0: invalid.Rows[0].GateIndex = 1; break;
        case 1: invalid.Rows[4].LapNumber = 9; break;
        case 2: invalid.Rows[4].ReferenceLapNumber = 1; break;
        case 3: invalid.Rows[2].CumulativeFeeSeconds = 0; break;
        case 4: invalid.Rows[1].IncludedFeeSeconds = 0; break;
        case 5: invalid.Rows[3].CumulativeDeltaSeconds = 99; break;
        case 6: invalid.Rows[4].Valid = false; break;
        case 7: invalid.Rows[3].ActualSectorSeconds = std::numeric_limits<double>::infinity(); break;
        case 8: invalid.GateCount = MeasuredLapMaxGates + 1; break;
        case 9: invalid.FasterGates = 1; break;
        case 10: invalid.LargestGainGate = 7; break;
        case 11: invalid.DeltaSeconds = 0; break;
        }
        const auto rejected = BuildMeasuredLapDebrief(invalid);
        assert(rejected.Status == LapDebriefStatus::InconsistentReceipt);
        assert(rejected.GateCount == 0 && rejected.FeeAffectedGates == 0);
    }

    auto boundary = Receipt(std::vector<double>(MeasuredLapMaxGates, 2.0),
        std::vector<double>(MeasuredLapMaxGates, 1.0),
        std::vector<double>(MeasuredLapMaxGates, 0.0));
    const auto maximum = BuildMeasuredLapDebrief(boundary);
    assert(maximum.Status == LapDebriefStatus::Complete && maximum.GateCount == MeasuredLapMaxGates);
    Window(maximum.StrongestLoss, 0, MeasuredLapMaxGates - 1, MeasuredLapMaxGates);
    for (int seed = 0; seed < 625; ++seed)
    {
        // Exhaustive 5^4 four-gate signed deltas with exact integer clocks.
        int choices = seed;
        std::vector<double> delta(4), actual(4);
        for (std::size_t i = 0; i < delta.size(); ++i)
        {
            delta[i] = choices % 5 - 2;
            choices /= 5;
            actual[i] = 10 + delta[i];
        }
        const auto checked = BuildMeasuredLapDebrief(Receipt(actual,
            std::vector<double>(4, 10), std::vector<double>(4, 0)));
        assert(checked.Status == LapDebriefStatus::Complete);
        BruteForce(delta, false, checked.StrongestGain);
        BruteForce(delta, true, checked.StrongestLoss);
    }
    std::cout << "PASS: 625 exhaustive four-gate deltas, 12 corrupt receipts, producer attribution, tie/lead and maximum-gate edge cases\n";
}
