#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioComparison.h"
#include <cassert>
#include <memory>
using namespace latebrake::studio;
int main() {
    const auto one=fixture::MakeTimeline(40);
    const auto two=fixture::MakeTimeline(60);
    auto first=std::make_unique<Session>();
    auto second=std::make_unique<Session>();
    for(std::size_t i=0;i<one.Size();++i)assert(first->Record(*one.At(i)));
    for(std::size_t i=0;i<two.Size();++i)assert(second->Record(*two.At(i)));
    assert(first->Seal());
    assert(second->Seal());
    auto result=CompareSessions(*first,*second);
    assert(result.valid);
    assert(result.sameAttempt);
    assert(result.sameRoster);
    assert(!result.officialRaceRankingKnown);
    assert(!result.changesSavedProgress);
    assert(result.sampledDurationDeltaSeconds>0.0);
    assert(result.cars.size()==CarCount);
    for(const auto& row:result.cars) {
        assert(row.valid);
        assert(row.sampleCoverageRatio>0.0);
        assert(!row.officialCarClassificationKnown);
    }
    HistoricalSeries history=SummarizeSessions(
        std::array<SessionReadout,1>{first->Readout()});
    assert(history.valid);
    assert(history.count==1);
    assert(!history.officialLeaderboard);
    assert(!SummarizeSessions({}).valid);
    const std::array<SessionReadout,2> duplicates{
        first->Readout(),first->Readout()};
    assert(!SummarizeSessions(duplicates).valid);
}
