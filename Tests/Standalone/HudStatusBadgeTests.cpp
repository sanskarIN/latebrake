#include "UI/HudStatusBadge.h"
#include "UI/HudTextBounds.h"
#include "UI/HudVerticalPlan.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
void Check(bool ok, const char* label)
{
    if (!ok)
    {
        std::cerr << "HUD status badge FAIL: " << label << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Near(double x, double y)
{
    return std::abs(x - y) <= 1e-8;
}

void CheckViewport(double w, double h, bool touch)
{
    using namespace latebrake;
    const auto layout = CalculateHudLayout(w, h);
    const auto lane = CalculateHudTextBounds(w, h, layout, touch);
    const auto vertical = CalculateHudVerticalPlan(w, h, layout, touch);
    Check(lane.Valid && vertical.Valid, "valid existing HUD plan");
    const auto save = CalculateHudStatusBadgeGeometry({lane.Left, lane.MaxWidthPixels,
        vertical.SaveWarningY, vertical.RaceStatusY, 80.0 * layout.Scale,
        12.0 * layout.Scale, 6.0 * layout.Scale, 3.0 * layout.Scale});
    const double outcomeBottom = std::min(vertical.FooterY,
        vertical.RaceStatusY + layout.LineHeight);
    const auto outcome = CalculateHudStatusBadgeGeometry({lane.Left, lane.MaxWidthPixels,
        vertical.RaceStatusY, outcomeBottom, 96.0 * layout.Scale,
        12.0 * layout.Scale, 6.0 * layout.Scale, 3.0 * layout.Scale});
    Check(save.Valid && outcome.Valid, "both simultaneous badges fit");
    Check(save.Backplate.Y + save.Backplate.Height <= outcome.Backplate.Y,
          "save badge never overlaps outcome");
    Check(outcome.Backplate.Y + outcome.Backplate.Height <= outcomeBottom &&
          outcome.Backplate.X + outcome.Backplate.Width <= lane.Right + 1e-8,
          "outcome respects vertical and horizontal lane");
    Check(outcome.TextX >= outcome.Backplate.X && outcome.TextY >= outcome.Backplate.Y,
          "text lies within opaque plate");
    if (touch)
    {
        const auto pads = CalculateTouchControlLayout(w, h);
        Check(pads.Valid &&
              outcome.Backplate.X + outcome.Backplate.Width < pads.Pause.X &&
              outcome.Backplate.Y + outcome.Backplate.Height <= pads.Throttle.Y + 1e-8 &&
              outcome.Backplate.Y + outcome.Backplate.Height <= pads.Steering.Y + 1e-8,
              "Android badge clears actual touch controls");
    }
}
}

int main()
{
    using namespace latebrake;
    CheckViewport(640.0, 360.0, false);
    CheckViewport(640.0, 360.0, true);
    CheckViewport(1920.0, 1080.0, false);

    const auto tight = CalculateHudStatusBadgeGeometry(
        {13.0, 100.0, 20.0, 30.0, 99.0, 9.0, 6.0, 6.0});
    Check(tight.Valid && Near(tight.PadX, 0.5) && Near(tight.PadY, 0.5),
          "tight lane shrinks padding without truncating");
    Check(Near(tight.Backplate.Width, 100.0) && Near(tight.Backplate.Height, 10.0),
          "fills exactly the reserved tight band");
    const auto flush = CalculateHudStatusBadgeGeometry(
        {13.0, 100.0, 20.0, 30.0, 100.0, 10.0, 60.0, 60.0});
    Check(flush.Valid && flush.PadX == 0.0 && flush.PadY == 0.0,
          "exactly fitting text keeps backplate with zero padding");
    const auto bounded = CalculateHudStatusBadgeGeometry(
        {0.0, 500.0, 0.0, 300.0, 50.0, 10.0, 1000.0, 1000.0});
    Check(bounded.Valid && bounded.PadX == HudStatusBadgeMaximumPadding &&
          bounded.PadY == HudStatusBadgeMaximumPadding, "caps oversized requested padding");

    auto in = HudStatusBadgeInput{13.0, 100.0, 20.0, 30.0, 40.0, 8.0, 2.0, 2.0};
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    const double huge = std::numeric_limits<double>::max();
    for (const auto& bad : {
        HudStatusBadgeInput{nan, 100, 20, 30, 40, 8, 2, 2},
        HudStatusBadgeInput{13, inf, 20, 30, 40, 8, 2, 2},
        HudStatusBadgeInput{huge, huge, 20, 30, 40, 8, 2, 2},
        HudStatusBadgeInput{13, 100, -1, 30, 40, 8, 2, 2},
        HudStatusBadgeInput{13, 100, 20, 20, 40, 8, 2, 2},
        HudStatusBadgeInput{13, 100, 20, 30, 101, 8, 2, 2},
        HudStatusBadgeInput{13, 100, 20, 30, 40, 11, 2, 2},
        HudStatusBadgeInput{13, 100, 20, 30, 0, 8, 2, 2},
        HudStatusBadgeInput{13, 100, 20, 30, 40, 8, -2, 2},
        HudStatusBadgeInput{13, 100, 20, 30, 40, 8, 2, nan}})
    {
        Check(!CalculateHudStatusBadgeGeometry(bad).Valid, "invalid geometry rejected");
    }
    Check(CalculateHudStatusBadgeGeometry(in).Valid, "ordinary badge fits");
    std::cout << "HUD status badge geometry passed.\n";
}
