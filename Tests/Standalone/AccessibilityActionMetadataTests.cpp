#include "Accessibility/ControlActionMetadata.h"
#include "AccessibilityTestSupport.h"

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    for (std::uint16_t raw = 1;
         raw < static_cast<std::uint16_t>(ControlAction::Count);
         ++raw)
    {
        const auto action = static_cast<ControlAction>(raw);
        const auto metadata = DescribeAction(action);
        Require(metadata.action == action, "metadata action identity");
        Require(!metadata.label.empty(), "metadata label present");
        Require(metadata.preferredContext == BindingContext::Any ||
                metadata.preferredContext == BindingContext::Driving ||
                metadata.preferredContext == BindingContext::Menu,
                "metadata context valid");
    }

    const auto steering = DescribeAction(ControlAction::Steer);
    Require(steering.valueKind == ActionValueKind::SignedAxis,
            "steering signed axis");
    Require(steering.safetyCritical, "steering safety critical");
    Require(SignalKindCompatible(steering, InputSignalKind::Axis),
            "steering axis compatible");
    Require(SignalKindCompatible(steering, InputSignalKind::Button),
            "digital steering fallback compatible");

    const auto throttle = DescribeAction(ControlAction::Throttle);
    Require(throttle.valueKind == ActionValueKind::PositiveAxis,
            "throttle positive axis");
    const auto pause = DescribeAction(ControlAction::Pause);
    Require(pause.valueKind == ActionValueKind::Digital, "pause digital");
    Require(pause.preferredContext == BindingContext::Any, "pause any context");
    Require(!SignalKindCompatible(pause, InputSignalKind::Axis),
            "pause axis incompatible");
    Require(SignalKindCompatible(pause, InputSignalKind::Button),
            "pause button compatible");

    const auto accept = DescribeAction(ControlAction::MenuAccept);
    Require(accept.preferredContext == BindingContext::Menu,
            "accept menu context");
    Require(accept.repeatable, "accept repeatable metadata");

    const auto none = DescribeAction(ControlAction::None);
    Require(none.action == ControlAction::None, "none metadata empty");
    Require(!SignalKindCompatible(none, InputSignalKind::Button),
            "none action has no compatible signal");

    return EXIT_SUCCESS;
}
