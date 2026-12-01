#include "InputControlTestFixtures.h"
#include "Input/ControlEventNormalizer.h"
#include "Input/ControlProfileCodec.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace
{
using namespace latebrake;
using namespace input_test;

void Require(bool value, const char* message)
{
    if (!value)
    {
        std::cerr << "InputControlStress: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void AxisEventSweep()
{
    auto profile = Profile();
    profile.Steering.InnerDeadzone = 0.03;
    profile.Steering.OuterDeadzone = 0.02;
    profile.Steering.Exponent = 1.25;
    Require(ValidateControlProfile(profile).Valid(), "sweep profile");

    ControlEventNormalizer normalizer;
    const auto axis = Layout().GamepadSteer;
    for (std::uint64_t i = 1; i <= 5000; ++i)
    {
        const int bucket = static_cast<int>(i % 2001u) - 1000;
        const double raw = static_cast<double>(bucket) / 1000.0;
        const auto intent = normalizer.Normalize(
            Event(axis, i, static_cast<double>(i) * 0.001,
                  raw, std::abs(raw) > 1.0e-9),
            profile,
            InputContext::Driving);
        Require(intent.Valid, "axis event normalized");
        Require(std::isfinite(intent.Value) &&
                intent.Value >= -1.0 && intent.Value <= 1.0,
                "axis event bounded");
        if (raw > 0.20)
        {
            Require(intent.Value > 0.0, "positive sign preserved");
        }
        if (raw < -0.20)
        {
            Require(intent.Value < 0.0, "negative sign preserved");
        }
    }
    Require(normalizer.AcceptedEvents() == 5000,
            "all sweep events accepted");
    Require(normalizer.RejectedEvents() == 0,
            "no sweep reject");
}

void ArchiveVariationSweep()
{
    for (std::uint64_t i = 1; i <= 250; ++i)
    {
        auto profile = Profile(1000 + i, "Stress profile");
        profile.Steering.InnerDeadzone =
            0.02 + static_cast<double>(i % 20u) * 0.01;
        profile.Steering.OuterDeadzone =
            0.01 + static_cast<double>(i % 8u) * 0.005;
        profile.Steering.Exponent =
            0.7 + static_cast<double>(i % 20u) * 0.07;
        profile.Throttle.Deadzone =
            static_cast<double>(i % 10u) * 0.01;
        profile.Brake.Deadzone =
            static_cast<double>((i + 3u) % 10u) * 0.01;
        profile.Accessibility.HudScale =
            0.80 + static_cast<double>(i % 15u) * 0.05;
        profile.Accessibility.TextScale =
            0.85 + static_cast<double>(i % 20u) * 0.05;
        profile.Accessibility.CameraMotionScale =
            static_cast<double>(i % 11u) / 10.0;
        profile.Accessibility.VibrationScale =
            static_cast<double>((i + 4u) % 11u) / 10.0;
        profile.Accessibility.HighContrast = (i % 2u) == 0u;
        profile.Accessibility.LargeFocusIndicator = (i % 3u) == 0u;

        Require(ValidateControlProfile(profile).Valid(),
                "varied profile valid");
        const auto encoded = EncodeControlProfile(profile);
        Require(encoded.Receipt.Valid, "varied encode");
        ControlProfile decoded;
        const auto receipt = DecodeControlProfile(
            encoded.Bytes, decoded);
        Require(receipt.Valid, "varied decode");
        const auto reencoded = EncodeControlProfile(decoded);
        Require(reencoded.Receipt.Valid &&
                encoded.Bytes == reencoded.Bytes,
                "canonical archive stable after import");
    }
}

void CalibrationGrid()
{
    AxisCalibration calibration;
    for (int exponentStep = 0; exponentStep <= 20; ++exponentStep)
    {
        calibration.Exponent =
            0.5 + static_cast<double>(exponentStep) * 0.1;
        for (int rawStep = -100; rawStep <= 100; ++rawStep)
        {
            const double raw = static_cast<double>(rawStep) / 100.0;
            const auto sample =
                ApplyAxisCalibration(raw, calibration);
            Require(sample.Valid, "calibration grid valid");
            Require(std::isfinite(sample.Value) &&
                    sample.Value >= -1.0 && sample.Value <= 1.0,
                    "calibration grid bounded");
        }
    }
}
} // namespace

int main()
{
    AxisEventSweep();
    ArchiveVariationSweep();
    CalibrationGrid();
    std::cout << "Input control stress tests passed.\n";
    return EXIT_SUCCESS;
}
