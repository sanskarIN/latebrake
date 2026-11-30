#include "Accessibility/PresentationAudit.h"
#include "AccessibilityPresentationTestSupport.h"
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    PresentationAudit audit;
    for(std::size_t i=0;i<PresentationAudit::Capacity+40;i++)
    {
        Require(audit.Record({PresentationAuditKind::CueShown,
                              static_cast<double>(i),i,0}),
                "record chronological");
    }
    Require(audit.Size()==PresentationAudit::Capacity,
            "audit bounded");
    Require(audit.Total()==PresentationAudit::Capacity+40,
            "total retained separately");
    Require(audit.Dropped()==40,"dropped count");
    Require(audit.At(0)->timestampSeconds==40.0,
            "oldest evicted");
    Require(!audit.Record({PresentationAuditKind::CueShown,1.0,0,0}),
            "time regression rejected");
    std::cout << "Accessibility presentation audit tests passed.\n";
}
