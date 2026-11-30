#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioArchive.h"
#include "ReplayStudio/ReplayStudioClips.h"
#include "ReplayStudio/ReplayStudioProject.h"
#include "ReplayStudio/ReplayStudioRenderModels.h"
#include "ReplayStudio/ReplayStudioSchematicCanvas.h"
#include "ReplayStudio/ReplayStudioTelemetryRibbon.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <type_traits>
#include <utility>

using namespace latebrake::studio;

namespace {
void Check(bool ok, const char* expression, int line) {
    if(!ok) {
        std::fprintf(stderr,"Timeline storage regression at line %d: %s\n",line,expression);
        std::abort();
    }
}
#define CHECK(x) Check(static_cast<bool>(x),#x,__LINE__)

static_assert(sizeof(Timeline)<=128, "Replay ring must be allocated outside the stack");
static_assert(sizeof(ClipEditor)<=16384,
    "Clip undo/redo history must not live in every Session stack frame");
static_assert(sizeof(ProjectHistory)<=65536,
    "Project undo/redo history must use bounded heap storage");
static_assert(sizeof(RenderPlan)<=1024,
    "Render primitive storage must not consume the Windows thread stack");
static_assert(sizeof(SchematicCanvas)<=1024,
    "Schematic command storage must not consume the Windows thread stack");
static_assert(sizeof(RibbonReport)<=1024,
    "Telemetry ribbon storage must not consume the Windows thread stack");
static_assert(std::is_nothrow_move_constructible_v<Timeline>);
static_assert(std::is_nothrow_move_assignable_v<Timeline>);

void MultipleWindowsRemainIndependent() {
    // Eight windows formerly occupied over 2.5 MiB of automatic storage.
    std::array<Timeline,8> timelines{};
    for(std::size_t n=0;n<timelines.size();++n) {
        CHECK(timelines[n].Size()==0);
        const double offset=1000.0*static_cast<double>(n);
        for(std::size_t frame=1;frame<=MaximumSamples+12;++frame)
            CHECK(timelines[n].Record(fixture::MakeFrame(frame,
                static_cast<double>(frame)*0.05,offset)).accepted);
        CHECK(timelines[n].Size()==MaximumSamples);
        CHECK(timelines[n].First()->sourceFrame==13);
        CHECK(timelines[n].Last()->sourceFrame==MaximumSamples+12);
    }
    const auto* retained=timelines[0].First();
    timelines[1].Reset();
    CHECK(timelines[1].Size()==0);
    CHECK(timelines[0].First()==retained);
    CHECK(timelines[2].FindFrame(13)==0);
    CHECK(timelines[2].FindFrame(MaximumSamples+12)==MaximumSamples-1);
}
void DeepCopyAndMove() {
    Timeline original=fixture::MakeTimeline(20);
    Timeline copy(original);
    CHECK(copy.Size()==20);
    CHECK(copy.First()!=original.First());
    CHECK(copy.First()->sourceFrame==original.First()->sourceFrame);
    Timeline assigned;
    assigned=copy;
    CHECK(assigned.First()!=copy.First());
    CHECK(assigned.Size()==20);
    assigned=assigned;
    CHECK(assigned.Size()==20);
    Timeline moved(std::move(copy));
    CHECK(moved.Size()==20);
    CHECK(copy.Size()==0);
    CHECK(copy.First()==nullptr);
    copy=std::move(moved);
    CHECK(copy.Size()==20);
    CHECK(moved.Size()==0);
    original.Reset();
    CHECK(original.Size()==0);
    CHECK(assigned.Size()==20);
    CHECK(copy.Size()==20);
}
void TransactionalCopyAndResetReuse() {
    Timeline source=fixture::MakeTimeline(9);
    Timeline dest=fixture::MakeTimeline(4);
    CHECK(source.CopyInto(source));
    CHECK(source.CopyInto(dest));
    CHECK(dest.Size()==9);
    CHECK(dest.First()!=source.First());
    const auto* oldFirst=dest.First();
    dest.Reset();
    CHECK(dest.Size()==0);
    CHECK(dest.Record(fixture::MakeFrame(1,0.05)).accepted);
    CHECK(dest.First()==oldFirst);
    CHECK(source.Size()==9);
    CHECK(dest.CopyInto(source));
    CHECK(source.Size()==1);
    CHECK(source.First()->sourceFrame==1);
}
void ArchiveUsesHeapBackedTimeline() {
    const Timeline source=fixture::MakeTimeline(12);
    const auto archive=EncodeArchive(source,{true,true,false,false});
    CHECK(archive.receipt.valid);
    Timeline decoded;
    CHECK(DecodeArchive(archive.bytes,decoded).valid);
    CHECK(decoded.Size()==12);
    CHECK(decoded.First()->sourceFrame==1);
    CHECK(decoded.Last()->sourceFrame==12);
}
} // namespace

int main() {
    MultipleWindowsRemainIndependent();
    DeepCopyAndMove();
    TransactionalCopyAndResetReuse();
    ArchiveUsesHeapBackedTimeline();
}
