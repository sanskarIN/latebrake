#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioAnnotations.h"
#include <cassert>
using namespace latebrake::studio;
int main() {
    const auto timeline=fixture::MakeTimeline(80);
    AnnotationNotebook notebook;
    assert(notebook.Bind(timeline));
    assert(ValidAnnotationRecord(notebook.Read(),timeline));
    assert(notebook.Add(timeline,20,0,AnnotationKind::BrakingMarker,
        "Brake earlier on the next lap","braking"));
    assert(notebook.Add(timeline,35,1,AnnotationKind::TrafficMarker,
        "Close gap observed in samples","traffic"));
    assert(notebook.Read().count==2);
    assert(notebook.Read().At(0)->id==1);
    assert(notebook.Read().At(0)->sourceFrame==20);
    assert(!notebook.Read().At(0)->simulationAuthority);
    assert(notebook.ConfirmHumanReview(timeline,1,true));
    assert(notebook.Read().At(0)->humanReviewConfirmed);
    assert(!notebook.Add(timeline,1000,0,AnnotationKind::DriverNote,"Not sampled","x"));
    assert(!notebook.Add(timeline,1,0,AnnotationKind::DriverNote,"<unsafe>","x"));
    assert(!notebook.Add(timeline,1,0,AnnotationKind::DriverNote,"valid","tag\nnewline"));
    std::array<std::uint64_t,AnnotationCapacity> hits{};
    assert(notebook.Search("gap",hits)==1);
    assert(hits[0]==2);
    assert(notebook.Search("braking",hits,0)==1);
    assert(notebook.Search("braking",hits,1)==0);
    assert(!notebook.Update(timeline,1,"<script>","bad"));
    assert(notebook.Update(timeline,1,"Corner entry braking","review"));
    assert(notebook.Read().At(0)->Body()=="Corner entry braking");
    auto snapshot=notebook.Read();
    assert(notebook.Remove(timeline,1));
    assert(notebook.Read().count==1);
    assert(!notebook.Remove(timeline,1));
    assert(notebook.Restore(timeline,snapshot));
    assert(notebook.Read().count==2);
    assert(ValidAnnotationRecord(notebook.Read(),timeline));
    snapshot.annotations[0].attempt=999;
    assert(!notebook.Restore(timeline,snapshot));
    assert(notebook.Read().count==2);
}
