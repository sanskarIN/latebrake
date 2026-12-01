#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioSession.h"
#include <cassert>
#include <memory>
using namespace latebrake::studio;
int main() {
    auto session=std::make_unique<Session>();
    assert(!session->Seal());
    const auto sample=fixture::MakeTimeline(100);
    for(std::size_t i=0;i<sample.Size();++i)
        assert(session->Record(*sample.At(i)));
    assert(session->Seal());
    assert(session->Sealed());
    assert(!session->Record(*sample.At(0)));
    assert(session->Readout().valid);
    assert(session->Readout().acceptedFrames==100);
    assert(session->Readout().attempt==17);
    assert(session->Readout().sampledSpeedKmh[0]>0);
    assert(session->Readout().closestOpponentMeters[0]>0);
    assert(session->Readout().quality!=QualityGrade::NoEvidence);
    assert(!session->Readout().changesAwards);
    assert(!session->Readout().changesOfficialTiming);
    assert(!session->Readout().changesProgressSave);
    assert(session->Index().Size()==100);
    assert(session->Evaluate(2.0).valid);
    assert(!session->Evaluate(20.0).valid);
    assert(session->Clips().Insert(session->Frames(),0,1,10,0,"First scene").accepted);
    assert(session->Notes().Add(session->Frames(),2,0,
        AnnotationKind::DriverNote,"Check this turn","review"));
    ArchivePolicy consent{true,true,false,false};
    auto saved=session->SaveLocalArchive(consent);
    assert(saved.receipt.valid);
    Session imported;
    assert(imported.LoadArchive(saved.bytes));
    assert(imported.Sealed()&&imported.Imported());
    assert(imported.Readout().imported);
    assert(!imported.Readout().changesProgressSave);
    assert(imported.Index().Size()==100);
    saved.bytes[50]^=0x40;
    assert(!imported.LoadArchive(saved.bytes));
    assert(!imported.Sealed());
}
