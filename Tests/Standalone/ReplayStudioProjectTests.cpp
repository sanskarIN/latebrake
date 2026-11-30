#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioProject.h"
#include <cassert>
#include <memory>
using namespace latebrake::studio;
int main() {
    const auto timeline=fixture::MakeTimeline(100);
    Session session;
    for(std::size_t i=0;i<timeline.Size();++i)
        assert(session.Record(*timeline.At(i)));
    assert(session.Seal());
    auto baseline=CreateProject(session,"Review project");
    assert(baseline);
    assert(ValidProjectSnapshot(*baseline,session.Frames()));
    assert(!CreateProject(session,"<unsafe>"));
    assert(session.Clips().Insert(session.Frames(),0,1,20,0,"Start").accepted);
    assert(session.Notes().Add(session.Frames(),12,0,
        AnnotationKind::DriverNote,"Brake earlier","corner"));
    auto first=CreateProject(session,"Project A");
    assert(first);
    assert(session.Clips().Insert(session.Frames(),1,25,40,1,"Second").accepted);
    assert(session.Notes().Add(session.Frames(),26,1,
        AnnotationKind::TrafficMarker,"Near traffic","traffic"));
    auto second=CreateProject(session,"Project B");
    assert(second);
    auto merged=MergeProjects(*first,*second,session.Frames());
    assert(merged.accepted);
    assert(merged.clipsAdded==1);
    assert(merged.clipsSkipped==1);
    assert(merged.annotationsAdded==1);
    assert(merged.annotationsSkipped==1);
    assert(ValidProjectSnapshot(*first,session.Frames()));
    assert(first->clips.count==2);
    assert(first->annotations.count==2);
    auto again=MergeProjects(*first,*second,session.Frames());
    assert(again.accepted);
    assert(again.clipsAdded==0);
    assert(again.annotationsAdded==0);
    assert(ApplyProject(*first,session));
    assert(session.Clips().Read().count==2);
    assert(session.Notes().Read().count==2);
    ProjectHistory history;
    assert(history.Bind(*baseline,session.Frames()));
    first->editRevision=1;
    assert(history.Commit(*first,session.Frames()));
    assert(history.Read().clips.count==2);
    assert(history.Undo(session.Frames()));
    assert(history.Read().clips.count==0);
    assert(history.Redo(session.Frames()));
    assert(history.Read().clips.count==2);
    assert(!history.Redo(session.Frames()));
    assert(!history.Commit(*baseline,session.Frames()));
    auto corrupt=*first;
    corrupt.permitsAuthorityImport=true;
    assert(!ValidProjectSnapshot(corrupt,session.Frames()));
    assert(!ApplyProject(corrupt,session));
}
