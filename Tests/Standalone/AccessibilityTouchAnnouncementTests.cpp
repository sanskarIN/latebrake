#include "Accessibility/AnnouncementQueue.h"
#include "Accessibility/TouchAccessibility.h"
#include "AccessibilityTestSupport.h"

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    TouchAccessibilityPreferences touch;
    auto layout = ResolveTouchLayout(touch, 1920.0, 1080.0, 1.0);
    Require(layout.valid, "default touch layout valid");
    Require(layout.minimumTargetPixels >= 44.0, "touch target minimum");
    Require(layout.leftControlFraction == 0.5, "balanced left fraction");
    Require(layout.rightControlFraction == 0.5, "balanced right fraction");

    touch.handedness = TouchHandedness::LeftDominant;
    touch.targetScale = 1.4;
    touch.holdScale = 1.5;
    layout = ResolveTouchLayout(touch, 1280.0, 720.0, 1.25);
    Require(layout.valid, "left-dominant layout valid");
    Require(layout.leftControlFraction > layout.rightControlFraction,
            "left-dominant layout favors left");
    Require(layout.commandHoldSeconds > 0.35, "hold scale increases command hold");
    Require(layout.minimumTargetPixels > 44.0, "larger target preference applied");

    touch.handedness = TouchHandedness::RightDominant;
    layout = ResolveTouchLayout(touch, 1280.0, 720.0, 1.25);
    Require(layout.rightControlFraction > layout.leftControlFraction,
            "right-dominant layout favors right");

    Require(TouchCommandCanActivate(touch, true, true, 0.6, 0.5),
            "fresh held command activates");
    Require(!TouchCommandCanActivate(touch, false, true, 1.0, 0.5),
            "touch that began outside rejected");
    Require(!TouchCommandCanActivate(touch, true, false, 1.0, 0.5),
            "non-fresh press rejected");
    Require(!TouchCommandCanActivate(touch, true, true, 0.2, 0.5),
            "short hold rejected");
    touch.requireFreshPressForCommands = false;
    Require(TouchCommandCanActivate(touch, true, false, 0.6, 0.5),
            "explicit non-fresh policy supported");

    TouchAccessibilityPreferences invalid = touch;
    invalid.targetScale = 5.0;
    Require(!ResolveTouchLayout(invalid, 1280.0, 720.0, 1.0).valid,
            "invalid touch preferences fail closed");
    Require(!ResolveTouchLayout(touch, 100.0, 100.0, 1.0).valid,
            "tiny viewport rejected");
    Require(!ResolveTouchLayout(touch, 1280.0, 720.0, 0.0).valid,
            "invalid dpi rejected");

    AccessibilityAnnouncementQueue queue;
    Require(queue.Push({"Controls connected", AnnouncementPriority::Info,
                        1.0, 1.0, 1}), "info announcement queued");
    Require(queue.Push({"Profile changed", AnnouncementPriority::Important,
                        1.1, 1.0, 2}), "important announcement queued");
    Require(queue.Push({"Input disconnected", AnnouncementPriority::Critical,
                        1.2, 2.0, 3}), "critical announcement queued");
    Require(queue.Size() == 3, "three announcements queued");
    Require(queue.Front() &&
            queue.Front()->priority == AnnouncementPriority::Critical,
            "critical announcement sorted first");
    Require(!queue.Dismiss(2.0), "minimum critical visibility preserved");
    Require(queue.Dismiss(3.3), "critical dismiss after hold");
    Require(queue.Front() &&
            queue.Front()->priority == AnnouncementPriority::Important,
            "important becomes front");

    Require(!queue.Push({"Profile changed duplicate", AnnouncementPriority::Info,
                         1.5, 1.0, 2}), "lower-priority duplicate suppressed");
    Require(queue.Push({"Profile changed critical", AnnouncementPriority::Critical,
                        1.6, 1.0, 2}), "higher-priority duplicate upgrades");
    Require(queue.Front()->priority == AnnouncementPriority::Critical,
            "upgraded duplicate reprioritized");

    queue.Reset();
    Require(queue.Size() == 0, "announcement reset");
    for (std::size_t i = 0; i < AccessibilityAnnouncementQueue::Capacity; ++i)
    {
        Require(queue.Push({
            "Info",
            AnnouncementPriority::Info,
            static_cast<double>(i),
            0.5,
            static_cast<std::uint32_t>(100 + i),
        }), "fill announcement capacity");
    }
    Require(!queue.Push({"More info", AnnouncementPriority::Info,
                         20.0, 0.5, 999}), "equal-priority overflow rejected");
    Require(queue.Push({"Critical", AnnouncementPriority::Critical,
                        21.0, 0.5, 1000}), "critical can replace lower priority");
    Require(queue.Front()->priority == AnnouncementPriority::Critical,
            "replacement critical at front");

    return EXIT_SUCCESS;
}
