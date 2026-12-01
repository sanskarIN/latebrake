#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioPreviewCache.h"
#include <cassert>
#include <cmath>
#include <memory>
using namespace latebrake::studio;
int main() {
    auto t=fixture::MakeTimeline(120);
    auto cache=std::make_unique<PreviewCache>();
    Rect map{10,10,640,360};
    auto frame=cache->Fetch(t,40,0,map);
    assert(frame.valid&&frame.key.sourceFrame==40);
    assert(!frame.sceneMutated&&!frame.gameplayAuthority);
    assert(frame.activeSeconds==2.0);
    assert(cache->Statistics().misses==1);
    auto again=cache->Fetch(t,40,0,map);
    assert(again.valid&&cache->Statistics().hits==1);
    assert(cache->Statistics().retained==1);
    assert(!cache->Fetch(t,500,0,map).valid);
    assert(!cache->Fetch(t,40,6,map).valid);
    assert(!cache->Fetch(t,40,0,{-1,0,1,1}).valid);
    auto modified=cache->Fetch(t,40,1,map);
    assert(modified.valid&&modified.key.focus==1);
    for(std::uint64_t i=1;i<=40;++i)
        assert(cache->Fetch(t,i,0,map).valid);
    assert(cache->Statistics().retained==MaximumPreviewCacheEntries);
    assert(cache->Statistics().evictions>0);
    cache->OnFocusLost();
    assert(cache->Statistics().retained==0);
    assert(!cache->Lookup(frame.key));
    assert(cache->Fetch(t,40,0,map).valid);
    Timeline changed;
    for(int i=0;i<10;++i) {
        auto f=fixture::MakeFrame(i+1,0.05*(i+1));
        f.attempt=99;
        assert(changed.Record(f).accepted);
    }
    auto another=cache->Fetch(changed,4,0,map);
    assert(another.valid&&another.key.attempt==99);
    assert(cache->Statistics().retained==1);
    assert(!cache->Lookup(frame.key));
    return 0;
}
