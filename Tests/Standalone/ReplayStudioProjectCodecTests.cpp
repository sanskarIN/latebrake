#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioProjectCodec.h"
#include <cassert>
#include <memory>
using namespace latebrake::studio;
int main() {
    const auto timeline=fixture::MakeTimeline(100);
    auto session=std::make_unique<Session>();
    for(std::size_t i=0;i<timeline.Size();++i)
        assert(session->Record(*timeline.At(i)));
    assert(session->Seal());
    assert(session->Clips().Insert(timeline,0,1,25,0,"Opening clip").accepted);
    assert(session->Clips().Insert(timeline,1,30,65,2,"Traffic sequence").accepted);
    assert(session->Notes().Add(timeline,32,2,AnnotationKind::DriverNote,
        "Check speed on approach","review",true));
    auto project=CreateProject(*session,"LateBrake offline project");
    assert(project);
    assert(!EncodeProject(*project,timeline,false).receipt.accepted);
    auto encoded=EncodeProject(*project,timeline,true);
    assert(encoded.receipt.accepted);
    assert(encoded.receipt.clips==2);
    assert(encoded.receipt.annotations==1);
    assert(encoded.bytes.size()<MaximumProjectBytes);
    ProjectSnapshot recovered;
    auto receipt=DecodeProject(encoded.bytes,timeline,recovered);
    assert(receipt.accepted);
    assert(recovered.Name()==project->Name());
    assert(recovered.clips.count==2);
    assert(recovered.annotations.count==1);
    assert(recovered.clips.clips[0].Title()=="Opening clip");
    assert(recovered.annotations.annotations[0].Body()=="Check speed on approach");
    assert(recovered.annotations.annotations[0].humanReviewConfirmed);
    assert(!recovered.includesRawPhysics);
    assert(!recovered.permitsAuthorityImport);
    auto broken=encoded.bytes;
    broken[45]^=0x10;
    assert(DecodeProject(broken,timeline,recovered).reason==Reject::ChecksumMismatch);
    assert(!recovered.valid);
    broken=encoded.bytes;
    broken.resize(broken.size()-1);
    assert(!DecodeProject(broken,timeline,recovered).accepted);
    broken=encoded.bytes;
    broken[0]='Z';
    assert(DecodeProject(broken,timeline,recovered).reason==Reject::UnsupportedArchive);
    assert(!DecodeProject({},timeline,recovered).accepted);
    Timeline empty;
    assert(!DecodeProject(encoded.bytes,empty,recovered).accepted);
}
