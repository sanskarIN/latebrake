#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioClips.h"
#include <cassert>
#include <limits>
using namespace latebrake::studio;
int main() {
    auto timeline=fixture::MakeTimeline();
    ClipEditor editor;
    assert(editor.Bind(timeline));
    assert(editor.Read().count==0);
    assert(editor.Read().valid);
    assert(editor.Insert(timeline,0,1,20,0,"Start and drive").accepted);
    assert(editor.Read().count==1);
    assert(editor.Read().At(0)->Title()=="Start and drive");
    assert(editor.Insert(timeline,1,20,40,1,"Second shot").accepted);
    assert(editor.Read().count==2);
    assert(editor.Split(timeline,1,30).accepted);
    assert(editor.Read().count==3);
    assert(editor.Read().At(1)->lastFrame==30);
    assert(editor.Read().At(2)->firstFrame==30);
    assert(editor.Duplicate(timeline,0).accepted);
    assert(editor.Read().count==4);
    assert(editor.Move(timeline,3,0).accepted);
    assert(editor.Read().At(0)->firstFrame==30);
    assert(editor.Trim(timeline,0,31,35).accepted);
    assert(editor.Read().At(0)->firstFrame==31);
    assert(editor.SetFocus(timeline,0,5).accepted);
    assert(editor.Read().At(0)->focus==5);
    assert(editor.SetRate(timeline,0,2.0).accepted);
    assert(editor.Read().At(0)->speed==2.0);
    assert(editor.Rename(timeline,0,"Close camera").accepted);
    assert(editor.Read().At(0)->Title()=="Close camera");
    assert(!editor.Rename(timeline,0,"<script>").accepted);
    assert(!editor.Trim(timeline,0,80,30).accepted);
    assert(!editor.SetRate(timeline,0,0.01).accepted);
    assert(!editor.Move(timeline,0,0).accepted);
    assert(ValidClipSequence(editor.Read(),timeline));
    const auto snapshot=editor.Read();
    assert(editor.Remove(timeline,0).accepted);
    assert(editor.Read().count==3);
    assert(editor.Undo(timeline).accepted);
    assert(editor.Read().count==4);
    assert(editor.Read().At(0)->Title()=="Close camera");
    assert(editor.Redo(timeline).accepted);
    assert(editor.Read().count==3);
    assert(editor.Restore(snapshot,timeline));
    assert(editor.Read().count==4);
    assert(editor.UndoCount()==0);
    assert(!editor.Undo(timeline).accepted);
    assert(!ValidTitle(" leading"));
    assert(!ValidTitle("trailing "));
    assert(!ValidTitle("line\nbreak"));
    assert(ValidTitle("Smooth corner 2"));
    assert(!editor.Insert(timeline,0,90,1,0,"oops").accepted);
    assert(!editor.Insert(timeline,0,1,3,6,"oops").accepted);
}
