#pragma once

#include "Input/ControlEventNormalizer.h"
#include "Input/InputDeviceArbitration.h"
#include "Input/InputDiagnostics.h"

#include <cstdint>
#include <limits>

namespace latebrake
{
struct HumanInputPipelineReadout final
{
    InputDeviceArbitrationReadout Device{};
    InputDiagnosticSnapshot Diagnostics{};
    std::uint64_t DeliveredIntents = 0;
    bool Focused = true;
};

class HumanInputPipeline final
{
public:
    explicit HumanInputPipeline(
        InputDeviceArbitrationConfig config = {}) noexcept
        : Devices(config)
    {
    }

    void Reset() noexcept
    {
        Devices.Reset();
        Normalizer.Reset();
        Diagnostics.Reset();
        Delivered = 0;
        LastDeliveredDevice = InputDeviceKind::Unknown;
        Focused = true;
    }

    bool Connect(InputDeviceKind device) noexcept
    {
        return Devices.Connect(device);
    }

    bool Disconnect(InputDeviceKind device, double nowSeconds) noexcept
    {
        const bool changed = Devices.Disconnect(device, nowSeconds);
        if (changed)
        {
            Normalizer.Reset();
            LastDeliveredDevice = InputDeviceKind::Unknown;
            Diagnostics.Record(InputDiagnosticEvent::DeviceDisconnect);
        }
        return changed;
    }

    void FocusLost() noexcept
    {
        Focused = false;
        Devices.FocusLost();
        Normalizer.Reset();
        LastDeliveredDevice = InputDeviceKind::Unknown;
        Diagnostics.Record(InputDiagnosticEvent::FocusLoss);
    }

    void FocusRestored(double nowSeconds) noexcept
    {
        Focused = true;
        Devices.FocusRestored(nowSeconds);
        Normalizer.Reset();
        LastDeliveredDevice = InputDeviceKind::Unknown;
        Diagnostics.Record(InputDiagnosticEvent::FocusRestore);
    }

    ControlIntent Process(
        const PortableInputEvent& event,
        const ControlProfile& profile,
        InputContext context) noexcept
    {
        if (!Focused || !Devices.Observe(event))
        {
            Diagnostics.Record(InputDiagnosticEvent::RejectedRawEvent);
            return {};
        }
        Diagnostics.Record(InputDiagnosticEvent::AcceptedRawEvent);

        const auto beforeDevice = LastDeliveredDevice;
        auto intent = Normalizer.Normalize(event, profile, context);
        if (!intent.Valid)
        {
            Diagnostics.Record(InputDiagnosticEvent::RejectedIntent);
            return {};
        }

        if (beforeDevice != InputDeviceKind::Unknown &&
            beforeDevice != intent.Device)
        {
            Diagnostics.Record(InputDiagnosticEvent::DeviceSwitch);
        }
        LastDeliveredDevice = intent.Device;
        Diagnostics.Record(InputDiagnosticEvent::AcceptedIntent);
        if (Delivered != std::numeric_limits<std::uint64_t>::max())
        {
            ++Delivered;
        }
        return intent;
    }

    HumanInputPipelineReadout Readout() const noexcept
    {
        HumanInputPipelineReadout out;
        out.Device = Devices.Readout();
        out.Diagnostics = Diagnostics.Read();
        out.DeliveredIntents = Delivered;
        out.Focused = Focused;
        return out;
    }

private:
    InputDeviceArbitrator Devices;
    ControlEventNormalizer Normalizer{};
    InputDiagnostics Diagnostics{};
    std::uint64_t Delivered = 0;
    InputDeviceKind LastDeliveredDevice = InputDeviceKind::Unknown;
    bool Focused = true;
};
} // namespace latebrake
