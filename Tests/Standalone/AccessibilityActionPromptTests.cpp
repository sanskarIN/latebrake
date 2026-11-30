#include "Accessibility/ActionPromptPresentation.h"
#include "AccessibilityPresentationTestSupport.h"
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    const auto profile=DefaultProfileForPrompts();
    const auto throttle=BuildActionPrompt(
        profile.bindings,ControlAction::Throttle,BindingContext::Driving,
        InputDeviceKind::KeyboardMouse);
    Require(throttle.valid && throttle.action==ControlAction::Throttle &&
            !throttle.actionLabel.empty(),"throttle prompt");
    Require(throttle.primary.device==InputDeviceKind::KeyboardMouse,
            "preferred keyboard prompt");
    const auto unknown=BuildActionPrompt(
        profile.bindings,ControlAction::None,BindingContext::Driving,
        InputDeviceKind::KeyboardMouse);
    Require(!unknown.valid,"none action rejected");
    ControlBinding e;
    e.action=ControlAction::Pause;
    e.context=BindingContext::Any;
    e.signal={InputDeviceKind::KeyboardMouse,InputSignalKind::Button,27,0};
    const auto glyph=DescribePromptGlyph(e);
    Require(glyph.valid && glyph.fallbackText=="Escape","escape label");
    std::cout << "Accessibility action prompt tests passed.\n";
}
