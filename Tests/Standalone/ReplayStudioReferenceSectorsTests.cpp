#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioReferenceSectors.h"
#include <cassert>
#include <cmath>
using namespace latebrake::studio;
int main() {
    assert(ReferenceCircuitLengthMeters()>180);
    assert(std::abs(ReferenceCircuitLengthMeters()-184.0)<1e-6);
    assert(std::abs(WrappedReferenceMotion(180.0,2.0,184.0)-6.0)<1e-8);
    assert(std::abs(WrappedReferenceMotion(2.0,180.0,184.0)+6.0)<1e-8);
    assert(!BuildReferenceSectorJournal({},0).valid);
    assert(!BuildReferenceSectorJournal(fixture::MakeTimeline(20),6).valid);
    Timeline t;
    // Move clockwise from the east-side south corner, then westward from
    // the north-east corner. No checkpoint or lap is granted by this math.
    for(std::uint64_t n=1;n<=65;++n) {
        auto f=fixture::MakeFrame(n,0.05*n);
        Point at;
        Point velocity;
        if(n<=37) {
            at={2800.0,-1800.0+(n-1)*100.0,0.0};
            velocity={0.0,2000.0,0.0};
        } else {
            at={2800.0-(n-37)*100.0,1800.0,0.0};
            velocity={-2000.0,0.0,0.0};
        }
        f.cars[0].position=at;
        f.cars[0].velocity=velocity;
        assert(t.Record(f).accepted);
    }
    auto review=BuildReferenceSectorJournal(t,0);
    assert(review.valid&&review.samples==65);
    assert(review.onReferenceRoad==65);
    assert(!review.grantsOfficialProgress&&!review.reportsOfficialLap);
    assert(review.passages>=1);
    const auto p=review.crossings[0];
    assert(p.valid&&!p.officialGateAccepted);
    assert(p.sourceFrameBefore<p.sourceFrameAfter);
    assert(p.sector==1);
    assert(p.approximatelyAtSeconds>1.0);
    auto compared=CompareReferencePassages(p,p);
    assert(compared.valid);
    assert(std::abs(compared.geometricTimingDifference)<1e-9);
    assert(!compared.elapsedOfficialSectorDelta);
    auto illegal=p;
    illegal.officialGateAccepted=true;
    assert(!CompareReferencePassages(p,illegal).valid);
    auto partial=BuildReferenceSectorJournal(t,0,{1.0,1.8},true);
    assert(partial.valid&&partial.samples>1);
    assert(!BuildReferenceSectorJournal(t,0,{8,9},true).valid);
    return 0;
}
