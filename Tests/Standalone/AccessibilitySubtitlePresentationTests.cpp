#include "Accessibility/SubtitlePresentation.h"
#include "AccessibilityPresentationTestSupport.h"
#include <array>
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    CaptionStyle style;
    const auto layout=ResolveCaptionLayout(style,1920,1080,32,120);
    Require(layout.valid && layout.estimatedLines>=1 &&
            layout.estimatedLines<=style.maxLines,"caption layout");
    Require(!ResolveCaptionLayout(style,200,100,0,10).valid,
            "tiny viewport rejected");
    CaptionTimeline line;
    Require(line.Push({CaptionSpeaker::System,"Brake",1.0,2.0,1,true,true}),
            "push caption");
    Require(!line.Push({CaptionSpeaker::System,"Brake",1.1,2.0,1,true,true}),
            "dedupe caption");
    std::array<CaptionEvent,CaptionTimeline::Capacity> active{};
    Require(line.Active(1.5,active)==1,"caption active");
    line.Prune(4.0);
    Require(line.Size()==0,"caption pruned");
    for(std::size_t i=0;i<CaptionTimeline::Capacity+5;i++)
    {
        line.Push({CaptionSpeaker::Environment,"road",10.0+i,1.0,
                   static_cast<std::uint64_t>(100+i),true,false});
    }
    Require(line.Size()==CaptionTimeline::Capacity && line.Dropped()>0,
            "bounded caption timeline");
    std::cout << "Accessibility subtitle presentation tests passed.\n";
}
