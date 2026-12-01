#include "Accessibility/HoldConfirmation.h"
#include "AccessibilityTestSupport.h"

#include <limits>

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    HoldConfirmation hold;
    Require(hold.Begin(1.0, 1.0), "hold confirmation begins");
    auto result = hold.Result();
    Require(result.state == HoldConfirmationState::Holding,
            "hold starts holding");
    Require(result.progress == 0.0, "hold starts zero progress");
    result = hold.Update(true, 1.25);
    Require(result.state == HoldConfirmationState::Holding,
            "partial hold remains holding");
    Require(result.progress == 0.25, "partial hold progress");
    result = hold.Update(true, 1.75);
    Require(result.progress == 0.75, "later hold progress");
    Require(!result.confirmed, "not confirmed early");
    result = hold.Update(true, 2.0);
    Require(result.state == HoldConfirmationState::Ready,
            "required hold reaches ready");
    Require(result.progress == 1.0, "ready progress complete");
    Require(result.confirmed, "ready confirmed");
    result = hold.Update(false, 2.1);
    Require(result.state == HoldConfirmationState::Ready,
            "terminal ready cannot be cancelled afterward");

    hold.Reset();
    Require(hold.Result().state == HoldConfirmationState::Idle,
            "hold reset idle");
    Require(hold.Begin(5.0, 0.5), "second hold begins");
    result = hold.Update(false, 5.2);
    Require(result.state == HoldConfirmationState::Cancelled,
            "released hold cancelled");
    Require(!result.confirmed, "cancelled hold unconfirmed");
    Require(!hold.Begin(-1.0, 1.0), "negative time rejected");
    Require(!hold.Begin(0.0, 0.1), "too-short hold rejected");
    Require(!hold.Begin(0.0, 6.0), "too-long hold rejected");
    Require(!hold.Begin(std::numeric_limits<double>::quiet_NaN(), 1.0),
            "nan start rejected");

    Require(hold.Begin(10.0, 1.0), "time-regression hold begins");
    result = hold.Update(true, 10.5);
    Require(result.progress == 0.5, "time-regression baseline progress");
    result = hold.Update(true, 10.25);
    Require(result.progress == 0.5, "time regression cannot rewind progress");
    Require(result.state == HoldConfirmationState::Holding,
            "time regression does not confirm");

    return EXIT_SUCCESS;
}
