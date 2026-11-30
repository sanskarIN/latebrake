#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioStoryboard.h"
#include <cassert>
using namespace latebrake::studio;
int main() {
    const auto timeline=fixture::MakeTimeline(100);
    ClipEditor editor;
    assert(editor.Bind(timeline));
    StoryboardController controller;
    assert(!controller.Bind(editor.Read(),timeline));
    for(std::uint64_t i=1;i<=20;++i)
        assert(editor.Insert(timeline,editor.Read().count,i,i+1,
            static_cast<int>(i%CarCount),"Small clip").accepted);
    assert(controller.Bind(editor.Read(),timeline));
    const Rect bounds{20,20,750,70};
    auto page=controller.Present(editor.Read(),timeline,bounds);
    assert(page.valid);
    assert(page.visibleCount==8);
    assert(page.totalPages==3);
    assert(!page.canPrevious);
    assert(page.canNext);
    auto selected=HitStoryboard(page,page.cards[2].bounds.x+1,
        page.cards[2].bounds.y+1);
    assert(selected.action==StoryboardAction::SelectClip);
    assert(selected.absoluteIndex==2);
    assert(controller.Navigate(selected,editor.Read(),timeline));
    auto next=HitStoryboard(page,page.nextPageButton.x+1,
        page.nextPageButton.y+1);
    assert(next.action==StoryboardAction::NextPage);
    assert(controller.Navigate(next,editor.Read(),timeline));
    page=controller.Present(editor.Read(),timeline,bounds);
    assert(page.page==1);
    assert(page.visibleCount==8);
    assert(page.canPrevious);
    assert(page.canNext);
    auto third=HitStoryboard(page,page.nextPageButton.x+1,
        page.nextPageButton.y+1);
    assert(controller.Navigate(third,editor.Read(),timeline));
    page=controller.Present(editor.Read(),timeline,bounds);
    assert(page.page==2);
    assert(page.visibleCount==4);
    assert(!page.canNext);
    assert(!HitStoryboard(page,-10,-10).consumed);
    assert(!BuildStoryboard(editor.Read(),timeline,{},0).valid);
    assert(!BuildStoryboard(editor.Read(),timeline,bounds,3).valid);
    assert(!BuildStoryboard(editor.Read(),timeline,bounds,0,200).valid);
}
