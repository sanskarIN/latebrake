#include "Accessibility/PresentationEvidence.h"
#include "AccessibilityPresentationTestSupport.h"
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    PresentationEvidenceChain chain;
    for(std::size_t i=0;i<PresentationEvidenceChain::Capacity+30;i++)
    {
        Require(chain.Append({
            PresentationAuditKind::CueShown,
            static_cast<double>(i),
            static_cast<std::uint64_t>(100+i),
            static_cast<std::uint32_t>(i%4)}),
            "append evidence");
    }
    Require(chain.Size()==PresentationEvidenceChain::Capacity,
            "bounded evidence");
    Require(chain.TailDigest()!=0,"tail digest");
    Require(chain.ValidateRetainedChain(),
            "retained chain authentic");
    const auto* first=chain.At(0);
    Require(first && first->sequence==31,
            "old evidence evicted without sequence reset");
    std::cout<<"Accessibility presentation evidence tests passed.\n";
}
