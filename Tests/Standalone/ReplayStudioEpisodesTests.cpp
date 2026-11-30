#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioEpisodes.h"
#include <cassert>
using namespace latebrake::studio;
int main() {
    const auto timeline=fixture::MakeTimeline(100);
    auto episodes=AnalyzeTrafficEpisodes(timeline);
    assert(episodes.valid);
    assert(episodes.count>0);
    assert(episodes.attempt==17);
    for(std::size_t i=0;i<episodes.count;++i) {
        const auto& episode=episodes.episodes[i];
        assert(episode.valid);
        assert(episode.interval.Valid());
        assert(episode.observations>=2);
        assert(episode.minimumGapCm<=1100.0);
        assert(!episode.officialOvertake);
        assert(!episode.collisionConfirmed);
    }
    auto focus=ReviewTrafficEpisodes(episodes,0);
    assert(focus.valid);
    assert(focus.episodes>0);
    assert(focus.cumulativeSeconds>0.0);
    assert(focus.officialPassingUnknown);
    assert(!ReviewTrafficEpisodes(episodes,6).valid);
    assert(!ValidEpisodeSettings({.authorizeOvertakingVerdict=true}));
    assert(!AnalyzeTrafficEpisodes(timeline,{.authorizeOvertakingVerdict=true}).valid);
    assert(!AnalyzeTrafficEpisodes({}).valid);
}
