#include "InputControlTestFixtures.h"
#include "Input/BindingCaptureSession.h"
#include "Input/HumanControlFrame.h"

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
        std::cerr << "InputBindingCaptureFrame: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void AnalogCapture()
{
    const auto layout = Layout();
    BindingCaptureSession capture;
    Require(capture.Begin(
                InputAction::Steer, InputDeviceKind::Gamepad, 1.0),
            "begin analog capture");
    Require(!capture.Observe(Event(
                layout.GamepadSteer, 1, 1.00, 0.5, true)),
            "held axis cannot capture before neutral");
    Require(!capture.Observe(Event(
                layout.GamepadSteer, 2, 1.10, 0.0, false)),
            "first neutral sample");
    Require(!capture.Observe(Event(
                layout.GamepadSteer, 3, 1.25, 0.0, false)),
            "neutral arms capture");
    Require(capture.Readout().Phase == BindingCapturePhase::Capturing,
            "capture armed");
    Require(capture.Observe(Event(
                layout.GamepadSteer, 4, 1.30, -0.7, true)),
            "meaningful axis captured");
    const auto result = capture.Readout();
    Require(result.Phase == BindingCapturePhase::Captured &&
            result.HasBinding,
            "captured state");
    Require(result.Binding.Action == InputAction::Steer &&
            result.Binding.Behavior == BindingBehavior::Analog &&
            result.Binding.Polarity == BindingPolarity::Full,
            "analog binding semantics");
}

void DigitalAxisAndTimeout()
{
    const auto layout = Layout();
    BindingCaptureConfig config;
    config.TimeoutSeconds = 1.0;
    BindingCaptureSession capture(config);
    Require(capture.Begin(
                InputAction::Steer,
                InputDeviceKind::KeyboardMouse,
                5.0,
                BindingPolarity::Negative),
            "begin digital steer capture");
    Require(!capture.Observe(Event(
                layout.KeyboardSteerLeft, 1, 5.05, 0.0, false)),
            "first released button");
    Require(!capture.Observe(Event(
                layout.KeyboardSteerLeft, 2, 5.20, 0.0, false)),
            "release arms capture");
    Require(capture.Observe(Event(
                layout.KeyboardSteerLeft, 3, 5.25, 1.0, true)),
            "digital axis captured");
    Require(capture.Readout().Binding.Polarity ==
            BindingPolarity::Negative,
            "digital polarity retained");

    capture.Reset();
    Require(capture.Begin(
                InputAction::MenuConfirm,
                InputDeviceKind::KeyboardMouse,
                10.0),
            "begin menu capture");
    capture.Tick(11.1);
    Require(capture.Readout().Phase == BindingCapturePhase::TimedOut,
            "capture timeout");
    Require(!capture.Observe(Event(
                layout.KeyboardMenuConfirm, 4, 11.2, 1.0, true)),
            "timed out capture terminal");
}

ControlIntent Intent(
    InputAction action,
    std::uint64_t sequence,
    double seconds,
    double value,
    bool pressed,
    bool toggled = false)
{
    ControlIntent intent;
    intent.Action = action;
    intent.Device = InputDeviceKind::Gamepad;
    intent.Sequence = sequence;
    intent.MonotonicSeconds = seconds;
    intent.Value = value;
    intent.Pressed = pressed;
    intent.Toggled = toggled;
    intent.Valid = true;
    return intent;
}

void FrameAccumulation()
{
    HumanControlFrameAccumulator frame;
    frame.BeginFrame();
    Require(frame.Apply(Intent(
                InputAction::Steer, 1, 1.0, -0.6, true)),
            "steer applied");
    Require(frame.Apply(Intent(
                InputAction::Throttle, 2, 1.01, 0.8, true)),
            "throttle applied");
    Require(frame.Apply(Intent(
                InputAction::Brake, 3, 1.02, 0.2, true)),
            "brake applied");
    Require(frame.Apply(Intent(
                InputAction::Nitro, 4, 1.03, 1.0, true)),
            "nitro applied");
    Require(frame.Apply(Intent(
                InputAction::GhostToggle, 5, 1.04, 1.0, true, true)),
            "ghost toggle applied");

    const auto& state = frame.Read();
    Require(state.Finite() &&
            state.Steering == -0.6 &&
            state.Throttle == 0.8 &&
            state.Brake == 0.2 &&
            state.Nitro &&
            state.GhostEnabled,
            "frame state");
    Require(!frame.Apply(Intent(
                InputAction::Throttle, 5, 1.05, 0.0, false)),
            "duplicate sequence denied");
    Require(frame.ExpireStale(2.0, 0.5),
            "stale held controls neutralized");
    Require(frame.Read().Steering == 0.0 &&
            frame.Read().Throttle == 0.0 &&
            frame.Read().Brake == 0.0 &&
            !frame.Read().Nitro,
            "stale frame neutral");
}
} // namespace

int main()
{
    AnalogCapture();
    DigitalAxisAndTimeout();
    FrameAccumulation();
    std::cout << "Binding capture and control frame tests passed.\n";
    return EXIT_SUCCESS;
}
