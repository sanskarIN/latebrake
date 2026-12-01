#include "ReplayStudioFixture.h"
#include <cassert>
#include <limits>
using namespace latebrake::studio;
int main() {
    Timeline t;
    assert(!t.HasPlayback());
    assert(t.Record(fixture::MakeFrame(1,0.05)).accepted);
    assert(t.Record(fixture::MakeFrame(2,0.10)).accepted);
    assert(t.HasPlayback());
    const auto middle=t.Evaluate(0.075);
    assert(ValidObservation(middle));
    assert(std::abs(middle.cars[0].position.x-7.5)<0.0001);
    assert(!middle.authoritative&&!middle.collisionEvaluated);
    assert(t.FindFrame(2).value()==1u);
    assert(!t.FindFrame(3));
    assert(!t.Evaluate(0.2).valid);
    auto stale=fixture::MakeFrame(2,0.15);
    assert(t.Record(stale).status==Reject::SequenceRollback);
    assert(t.Refusals()==1);
    auto far=fixture::MakeFrame(3,0.15,99999.0);
    assert(t.Record(far).status==Reject::ImpossibleMotion);
    assert(t.Size()==2);
    auto next=fixture::MakeFrame(3,0.15);
    next.cars[0].actor=500;
    assert(t.Record(next).status==Reject::RosterMismatch);
    assert(t.Record(fixture::MakeFrame(3,0.15)).accepted);
    assert(t.Size()==3);
    Timeline copy;
    assert(t.CopyInto(copy));
    assert(copy.Size()==3);
    assert(copy.FindFrame(3).value()==2);
    copy.Reset();
    assert(copy.Size()==0);
    Timeline rolling;
    for(std::size_t i=1;i<=MaximumSamples+50;++i)
        assert(rolling.Record(fixture::MakeFrame(i,static_cast<double>(i)*0.05)).accepted);
    assert(rolling.Size()==MaximumSamples);
    assert(rolling.First()->sourceFrame==51);
    assert(rolling.Last()->sourceFrame==MaximumSamples+50);
    assert(rolling.FindFrame(51).value()==0);
    assert(!rolling.FindFrame(50));
    assert(rolling.Evaluate(10.0).valid);
    assert(!rolling.Evaluate(std::numeric_limits<double>::quiet_NaN()).valid);
    assert(!rolling.Evaluate(std::numeric_limits<double>::infinity()).valid);
    auto broken=fixture::MakeFrame(1,0.05);
    broken.cars[2].position.x=std::numeric_limits<double>::quiet_NaN();
    assert(ValidateFrame(broken)==Reject::InvalidChassis);
    broken=fixture::MakeFrame(1,0.05);
    broken.cars[2].actor=broken.cars[1].actor;
    assert(ValidateFrame(broken)==Reject::DuplicateActor);
}
