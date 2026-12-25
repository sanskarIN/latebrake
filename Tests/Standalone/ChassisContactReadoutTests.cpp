#include "Vehicles/ChassisContactReadout.h"
#include "Telemetry/SimulationGroundCoverage.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
void Require(bool yes, const char* message)
{
    if (!yes)
    {
        std::cerr << "ChassisContactReadout FAIL: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}
}

int main()
{
    using namespace latebrake;
    const int expected[] = {0, 0, 45, 75, 100};
    for (int n = 0; n < 5; ++n)
    {
        ChassisGroundContactSample input{};
        input.DeltaSeconds = 1.0 / 60.0;
        input.PhysicsReady = true;
        for (int i = 0; i < 4; ++i)
            input.Probes[static_cast<unsigned>(i)] = {i < n, 36.0, 1.0};
        const auto sample = EvaluateChassisGroundContact(input);
        const auto report = DescribeChassisContact(sample);
        Require(report.Live && report.QualifiedProbes == n &&
                    report.DriveTractionPercent == expected[n],
                "HUD exactly reports physically applied contact scale");
        const auto requiredState = n == 4 ? ChassisContactStatus::Full :
            n >= 2 ? ChassisContactStatus::Partial :
            ChassisContactStatus::Airborne;
        Require(report.Status == requiredState,
                "HUD state must distinguish actual grounded and unsupported car");
    }

    Require(!DescribeChassisContact({}).Live,
            "unset run/restart cannot advertise a false grounded state");
    const double nan = std::numeric_limits<double>::quiet_NaN();
    Require(!DescribeChassisContact({true, 4, nan, true}).Live,
            "untrusted nonfinite contact cannot enter visible HUD");
    Require(!DescribeChassisContact({true, 2, 1.0, true}).Live,
            "inconsistent stored fraction cannot advertise full contact");
    Require(!DescribeChassisContact({true, 4, 1.0, false}).Live,
            "inconsistent suspension/drive state cannot enter the HUD");
    Require(!DescribeChassisContact({true, 5, 1.0, true}).Live,
            "imaginary fifth trace cannot be accepted");
    for (int i = 0; i < 25000; ++i)
    {
        const int count = i % 5;
        const auto scale = expected[count] / 100.0;
        const ChassisGroundContactOutput accepted{
            true, count, scale, count >= 2
        };
        const auto report = DescribeChassisContact(accepted);
        Require(report.Live &&
                report.DriveTractionPercent == expected[count] &&
                report.QualifiedProbes == count &&
                report.DriveTractionPercent >= 0 &&
                report.DriveTractionPercent <= 100,
                "25k contact readouts match exact force policy without drift");
    }

    const auto full = DescribeChassisContact({true, 4, 1.0, true});
    const auto partial = DescribeChassisContact({true, 2, .45, true});
    const auto unsupported = DescribeChassisContact({true, 1, 0.0, false});
    auto close = [](double a, double b) { return std::abs(a - b) < 1.0e-8; };

    for (int fps : {30, 60, 120, 240})
    {
        SimulationGroundCoverage window;
        for (int i = 0; i <= 4 * fps; ++i)
        {
            const double time = static_cast<double>(i) / fps;
            window.Observe(time, full, true);
            window.Observe(time, full, true);
        }
        const auto four = window.Read();
        Require(four.HasCoverage && close(four.FullSeconds, 4.0) &&
                close(four.ObservedSeconds, 4.0) &&
                four.PartialSeconds == 0.0 && four.UnsupportedSeconds == 0.0,
                "4s of stationary conditions is independent of repeated draws and sampled cadence");
        for (int i = 4 * fps + 1; i <= 8 * fps; ++i)
            window.Observe(static_cast<double>(i) / fps, partial, true);
        const auto rolled = window.Read();
        Require(rolled.HasCoverage && close(rolled.FullSeconds, 0.0) &&
                close(rolled.ObservedSeconds, 4.0 - 1.0 / fps) &&
                close(rolled.PartialSeconds, rolled.ObservedSeconds),
                "old bins evict exactly and unknown transition interval is not counted");
        for (int i = 8 * fps + 1; i <= 12 * fps; ++i)
            window.Observe(static_cast<double>(i) / fps, unsupported, true);
        const auto air = window.Read();
        Require(air.HasCoverage && close(air.FullSeconds, 0.0) &&
                close(air.UnsupportedSeconds, 4.0 - 1.0 / fps) &&
                close(air.ObservedSeconds, air.UnsupportedSeconds),
                "under-supported probes are not mistaken for missing telemetry");
    }

    SimulationGroundCoverage gaps;
    // 0..1.5s full, 1.5..2.5 missing, 2.5..4 partial. This deliberately
    // differs from a trace padded with the last valid status.
    for (int i = 0; i <= 90; ++i)
        gaps.Observe(i / 60.0, full, true);
    for (int i = 150; i <= 240; ++i)
        gaps.Observe(i / 60.0, partial, true);
    const auto missing = gaps.Read();
    Require(missing.HasCoverage &&
            close(missing.FullSeconds, 1.5) &&
            close(missing.PartialSeconds, 1.5) &&
            close(missing.ObservedSeconds, 3.0),
            "hitch or skipped DrawHUD cannot invent one second of contact");
    gaps.Observe(4.0, unsupported, true);
    Require(!gaps.Read().HasCoverage,
            "conflicting duplicate hides its uncertain current observation");
    gaps.Observe(4.0 + 1.0/60.0, unsupported, true);
    Require(close(gaps.Read().ObservedSeconds, 3.0),
            "a conflicting duplicate cannot bridge to a new force category");
    auto corrupt = partial;
    corrupt.DriveTractionPercent = 100;
    gaps.Observe(4.05, corrupt, true);
    Require(!gaps.Read().HasCoverage,
            "incoherent status and matched force percentage fail closed");
    gaps.Observe(4.06, full, false);
    Require(!gaps.Read().HasCoverage && gaps.Read().ObservedSeconds == 0.,
            "pause, restart or Arcade context is not certified past the boundary");
    for (int i = 0; i <= 120; ++i)
        gaps.Observe(5.0 + i/60.0, partial, true);
    Require(close(gaps.Read().ObservedSeconds, 2.0),
            "qualified restart gets a fresh rolling window");
    gaps.Observe(6.0, full, true);
    Require(!gaps.Read().HasCoverage,
            "backwards clock invalidates older bins instead of filling a negative interval");
    gaps.Observe(nan, full, true);
    Require(!gaps.Read().HasCoverage, "nonfinite race time cannot index the history");

    SimulationGroundCoverage longRun;
    for (int i = 0; i <= 180000; ++i)
    {
        const auto state = i % 113 >= 107 ? unsupported :
            i % 57 >= 50 ? partial : full;
        longRun.Observe(static_cast<double>(i)/120., state, true);
        const auto live = longRun.Read();
        Require(live.ObservedSeconds >= 0.0 && live.ObservedSeconds <= 4.0+1.0e-9 &&
                close(live.FullSeconds + live.PartialSeconds + live.UnsupportedSeconds,
                      live.ObservedSeconds),
                "long-run ring never accumulates older bins or negative missing time");
    }

    std::cout << "Chassis contact HUD readouts verified.\n";
    return EXIT_SUCCESS;
}
