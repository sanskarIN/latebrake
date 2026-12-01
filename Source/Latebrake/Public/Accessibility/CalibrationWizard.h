#pragma once

#include "Accessibility/AxisCalibration.h"
#include "Accessibility/ControlProfile.h"

#include <cmath>
#include <cstdint>

namespace latebrake::accessibility
{
enum class CalibrationStage : std::uint8_t
{
    Idle,
    SteeringRest,
    SteeringTravel,
    ThrottleRest,
    ThrottleTravel,
    BrakeRest,
    BrakeTravel,
    Review,
    Complete,
    Failed,
};

struct CalibrationWizardResult final
{
    CalibrationStage stage = CalibrationStage::Idle;
    DeviceCalibration calibration{};
    bool canAdvance = false;
    bool complete = false;
};

class CalibrationWizard final
{
public:
    bool Begin(InputDeviceKind device) noexcept
    {
        Reset();
        if (device != InputDeviceKind::Gamepad &&
            device != InputDeviceKind::Wheel)
        {
            stage_ = CalibrationStage::Failed;
            return false;
        }
        calibration_.device = device;
        calibration_.hasSteering = true;
        calibration_.hasThrottle = true;
        calibration_.hasBrake = true;
        stage_ = CalibrationStage::SteeringRest;
        return true;
    }

    void Reset() noexcept
    {
        stage_ = CalibrationStage::Idle;
        steering_.Reset();
        throttle_.Reset();
        brake_.Reset();
        calibration_ = {};
    }

    bool Observe(double raw) noexcept
    {
        if (!std::isfinite(raw))
        {
            stage_ = CalibrationStage::Failed;
            return false;
        }
        switch (stage_)
        {
            case CalibrationStage::SteeringRest:
                return steering_.ObserveRest(raw);
            case CalibrationStage::SteeringTravel:
                return steering_.ObserveTravel(raw);
            case CalibrationStage::ThrottleRest:
                return throttle_.ObserveRest(raw);
            case CalibrationStage::ThrottleTravel:
                return throttle_.ObserveTravel(raw);
            case CalibrationStage::BrakeRest:
                return brake_.ObserveRest(raw);
            case CalibrationStage::BrakeTravel:
                return brake_.ObserveTravel(raw);
            default:
                return false;
        }
    }

    bool Advance() noexcept
    {
        if (!CanAdvance())
        {
            return false;
        }
        switch (stage_)
        {
            case CalibrationStage::SteeringRest:
                stage_ = CalibrationStage::SteeringTravel;
                return true;
            case CalibrationStage::SteeringTravel:
                calibration_.steering = steering_.Estimate().calibration;
                stage_ = CalibrationStage::ThrottleRest;
                return true;
            case CalibrationStage::ThrottleRest:
                stage_ = CalibrationStage::ThrottleTravel;
                return true;
            case CalibrationStage::ThrottleTravel:
                calibration_.throttle = throttle_.Estimate().calibration;
                stage_ = CalibrationStage::BrakeRest;
                return true;
            case CalibrationStage::BrakeRest:
                stage_ = CalibrationStage::BrakeTravel;
                return true;
            case CalibrationStage::BrakeTravel:
                calibration_.brake = brake_.Estimate().calibration;
                stage_ = CalibrationStage::Review;
                return true;
            case CalibrationStage::Review:
                if (!calibration_.Valid())
                {
                    stage_ = CalibrationStage::Failed;
                    return false;
                }
                stage_ = CalibrationStage::Complete;
                return true;
            default:
                return false;
        }
    }

    bool CanAdvance() const noexcept
    {
        switch (stage_)
        {
            case CalibrationStage::SteeringRest:
                return steering_.RestSamples() >= 8;
            case CalibrationStage::SteeringTravel:
                return steering_.Estimate().fullRangeObserved;
            case CalibrationStage::ThrottleRest:
                return throttle_.RestSamples() >= 8;
            case CalibrationStage::ThrottleTravel:
                return throttle_.Estimate().fullRangeObserved;
            case CalibrationStage::BrakeRest:
                return brake_.RestSamples() >= 8;
            case CalibrationStage::BrakeTravel:
                return brake_.Estimate().fullRangeObserved;
            case CalibrationStage::Review:
                return calibration_.Valid();
            default:
                return false;
        }
    }

    CalibrationWizardResult Result() const noexcept
    {
        return {
            stage_,
            calibration_,
            CanAdvance(),
            stage_ == CalibrationStage::Complete,
        };
    }

private:
    CalibrationStage stage_ = CalibrationStage::Idle;
    AxisCalibrationSession steering_{};
    AxisCalibrationSession throttle_{};
    AxisCalibrationSession brake_{};
    DeviceCalibration calibration_{};
};
} // namespace latebrake::accessibility
