#include "Accessibility/PresentationDiagnostics.h"
#include "AccessibilityPresentationTestSupport.h"
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    SemanticPalette palette=HighContrastPalette(false);
    CuePreferences cues;
    CaptionStyle captions;
    MenuFocusGraph graph;
    graph.Add({1,0,0,0,0,true,true});
    auto report=DiagnosePresentation(
        palette,cues,captions,&graph,nullptr);
    Require(report.ready && report.issueCount==0,"ready report");
    palette.foreground=palette.background;
    report=DiagnosePresentation(
        palette,cues,captions,&graph,nullptr);
    Require(!report.ready &&
            HasFlag(report.flags,PresentationDiagnosticFlag::LowContrast),
            "low contrast flagged");
    MenuFocusGraph broken;
    broken.Add({2,0,99,0,0,true,true});
    report=DiagnosePresentation(
        HighContrastPalette(false),cues,captions,&broken,nullptr);
    Require(HasFlag(report.flags,
        PresentationDiagnosticFlag::InvalidFocusGraph),
        "focus graph flagged");
    std::cout<<"Accessibility presentation diagnostics tests passed.\n";
}
