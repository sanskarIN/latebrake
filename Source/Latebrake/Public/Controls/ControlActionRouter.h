#pragma once

#include "Controls/ControlActionState.h"
#include "Controls/ControlBindingProfile.h"
#include "Controls/ControlDeviceMapping.h"
#include <array>
#include <cstddef>

namespace latebrake::controls
{
struct RoutedInput final
{
    InputSample Source{};
    ActionSignal Signal{};
    std::size_t BindingIndex = 0;
    bool ContextAllowed = false;
    bool Canonicalized = false;
    bool Valid = false;
};

struct RoutingBatch final
{
    std::array<RoutedInput, MaximumBindings> Outputs{};
    std::size_t Count = 0;
    std::size_t ContextRejected = 0;
    std::size_t Unbound = 0;
    std::size_t Invalid = 0;
    bool Truncated = false;
    bool Valid = false;
};

class ActionRouter final
{
public:
    void SetMappingTable(DeviceMappingTable mappings) noexcept
    {
        Mappings_ = std::move(mappings);
        ++Revision_;
    }

    [[nodiscard]] RoutingBatch Route(const ControlBindingProfile& profile,
                                     const InputSample& sample,
                                     const ContextPolicy& context) const noexcept
    {
        RoutingBatch batch;
        if (!sample.Valid() || !context.Valid || !profile.Audit().Valid) return batch;
        const auto canonical = CanonicalizeControl(sample.Control, Mappings_);
        if (!canonical)
        {
            batch.Invalid = 1;
            batch.Valid = true;
            return batch;
        }
        bool matched = false;
        for (std::size_t i = 0; i < profile.Size(); ++i)
        {
            const auto* binding = profile.At(i);
            if (!binding || !binding->Valid() || !binding->Enabled) continue;
            if (binding->Control != *canonical) continue;
            matched = true;
            if (!LayerAllowed(binding->Layer, context))
            {
                ++batch.ContextRejected;
                continue;
            }
            if (batch.Count >= batch.Outputs.size())
            {
                batch.Truncated = true;
                continue;
            }
            RoutedInput routed;
            routed.Source = sample;
            routed.Source.Control = *canonical;
            routed.BindingIndex = i;
            routed.ContextAllowed = true;
            routed.Canonicalized = *canonical != sample.Control;
            routed.Signal.Action = binding->Action;
            routed.Signal.Device = sample.Device;
            routed.Signal.Edge = sample.Edge;
            routed.Signal.ClockSeconds = sample.ClockSeconds;
            routed.Signal.Value = NormalizeValue(*binding, sample);
            routed.Signal.Consumed = binding->ConsumesInput;
            routed.Signal.Reason = ArbitrationReason::FreshActivity;
            routed.Signal.Valid = true;
            routed.Valid = true;
            batch.Outputs[batch.Count++] = routed;
        }
        if (!matched) ++batch.Unbound;
        batch.Valid = true;
        return batch;
    }

    [[nodiscard]] std::uint64_t Revision() const noexcept { return Revision_; }

private:
    static double NormalizeValue(const ActionBinding& binding,
                                 const InputSample& sample) noexcept
    {
        if (!binding.Control.IsAxis())
            return sample.Edge == InputEdge::Released ? 0.0 : 1.0;
        double value = ClampSigned(sample.Value);
        switch (binding.Axis)
        {
        case AxisSemantic::Signed:
            return value;
        case AxisSemantic::PositiveOnly:
        case AxisSemantic::Trigger:
        case AxisSemantic::WheelPedal:
            return Clamp01(value);
        case AxisSemantic::NegativeOnly:
            return Clamp01(-value);
        case AxisSemantic::None:
            break;
        }
        return 0.0;
    }

    DeviceMappingTable Mappings_ = StandardDeviceMappings();
    std::uint64_t Revision_ = 1;
};

} // namespace latebrake::controls
