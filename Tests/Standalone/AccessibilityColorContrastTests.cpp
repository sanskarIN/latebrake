#include "Accessibility/ColorContrast.h"
#include "AccessibilityPresentationTestSupport.h"
#include <cmath>
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    const RgbColor black{0,0,0,1};
    const RgbColor white{1,1,1,1};
    Require(std::abs(ContrastRatio(black, white) - 21.0) < 1e-9,
            "black-white ratio");
    Require(AssessContrast(white, black).normalText,
            "white on black normal text");
    Require(PaletteHasRedundantContrast(HighContrastPalette(false)),
            "dark high-contrast palette");
    Require(PaletteHasRedundantContrast(HighContrastPalette(true)),
            "light high-contrast palette");
    Require(!AssessContrast({0.5,0.5,0.5,1},{0.5,0.5,0.5,1}).normalText,
            "same gray is not qualified");
    Require(ContrastRatio({-1,0,0,1},white)==0.0,
            "invalid color fails closed");
    const auto over=CompositeOver({1,0,0,0.5},black);
    Require(over.Valid() && over.r>0.49 && over.r<0.51,
            "alpha composite");
    std::cout << "Accessibility color contrast tests passed.\n";
}
