#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioSearch.h"
#include <cassert>
#include <limits>
using namespace latebrake::studio;
int main() {
    FrameIndex index;
    Timeline empty;
    assert(!index.Rebuild(empty));
    const auto timeline=fixture::MakeTimeline(100);
    assert(index.Rebuild(timeline));
    assert(index.Size()==100);
    assert(index.Attempt()==17);
    auto all=index.Query({});
    assert(all.valid&&all.count==100&&all.matchedTotal==100);
    assert(!all.hasMore);
    FrameSearchQuery query;
    query.focusSlot=0;
    query.otherSlot=1;
    query.maximumPairGapCm=500.0;
    query.minimumSpeedKmh=3.0;
    query.maximumSpeedKmh=4.0;
    assert(ValidFrameSearchQuery(query));
    auto filtered=index.Query(query,0,12);
    assert(filtered.valid&&filtered.count==12);
    assert(filtered.hasMore&&filtered.matchedTotal==100);
    assert(filtered.rows[0].hasPairGap);
    assert(filtered.rows[0].sourceFrame==1);
    assert(filtered.nextOffset==12);
    auto second=index.Query(query,filtered.nextOffset,12);
    assert(second.count==12&&second.rows[0].sourceFrame==13);
    auto nearest=index.Nearest(3.17,query);
    assert(nearest&&std::abs(nearest->seconds-3.15)<0.0001);
    query.maximumPairGapCm=100.0;
    assert(index.Query(query).count==0);
    query.otherSlot=0;
    assert(!ValidFrameSearchQuery(query));
    assert(!index.Query(query).valid);
    query.otherSlot=-1;
    query.maximumPairGapCm=2'000'000.0;
    query.minimumSpeedKmh=std::numeric_limits<double>::quiet_NaN();
    assert(!index.Query(query).valid);
    assert(!index.Nearest(0.1,query));
    query=FrameSearchQuery{};
    query.filterTime=true;
    query.time={1.0,1.5};
    assert(index.Query(query).count==11);
    query.earliestFrame=30;
    query.latestFrame=35;
    assert(index.Query(query).count==1);
    assert(!index.Query(query,0,129).valid);
    assert(index.Query(query,99,20).count==0);
}
