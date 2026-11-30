#include "PhysicalRaceTelemetryTestFixtures.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <set>

using namespace latebrake::racecraft::telemetry;
using namespace latebrake::racecraft::telemetry::test;

static void CapacityContracts()
{
    Require(FleetSize == 6,
            "telemetry contract remains six physical cars");
    Require(PairCount == 15,
            "six physical cars produce fifteen unique pairs");
    Require(TelemetryHistoryCapacity == 512,
            "history capacity remains explicitly bounded");
    Require(IncidentCapacity == 256,
            "incident capacity remains explicitly bounded");
    Require(ReplayBookmarkCapacity == 192,
            "replay capacity remains explicitly bounded");
    Require(PassEventCapacity == 128,
            "pass event capacity remains explicitly bounded");
}

static void PairIndexIsUniqueAndSymmetric()
{
    std::set<int> indices;
    for (int first = 0; first < FleetSize; ++first)
    {
        for (int second = first + 1; second < FleetSize; ++second)
        {
            const int forward = PairIndex(first, second);
            const int reverse = PairIndex(second, first);
            Require(forward >= 0 && forward < PairCount,
                    "pair index remains inside fifteen-pair storage");
            Require(forward == reverse,
                    "pair index is symmetric by slot order");
            Require(indices.insert(forward).second,
                    "each unordered pair has a unique storage index");
        }
    }
    Require(static_cast<int>(indices.size()) == PairCount,
            "all fifteen pair indices are represented exactly once");
    Require(PairIndex(-1, 0) < 0,
            "negative slot has no pair index");
    Require(PairIndex(0, FleetSize) < 0,
            "out-of-range slot has no pair index");
    Require(PairIndex(2, 2) < 0,
            "same slot has no pair index");
}

static void ActorAndSlotLookupContracts()
{
    const auto frame = MakeFrame();
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        const auto actor = frame.Cars[static_cast<std::size_t>(slot)].Identity.Actor;
        const auto found = SlotForActor(frame, actor);
        Require(found.has_value() && *found == slot,
                "actor lookup returns original physical slot");
    }
    Require(!SlotForActor(frame, 0).has_value(),
            "zero actor cannot resolve a slot");
    Require(!SlotForActor(frame, 999999999u).has_value(),
            "unknown actor cannot resolve a slot");
}

static void AngleSeamContracts()
{
    const double nearPositivePi = Pi - 0.01;
    const double nearNegativePi = -Pi + 0.01;
    const double delta = AngleDelta(nearPositivePi, nearNegativePi);
    Require(std::abs(delta) < 0.05,
            "angle delta crosses pi seam through short direction");
    const double middle = LerpAngle(
        nearPositivePi,
        nearNegativePi,
        0.5);
    Require(std::abs(std::abs(middle) - Pi) < 0.05,
            "angle interpolation stays near physical pi seam");
    Require(std::abs(NormalizeAngle(3.0 * Pi) - Pi) < 1.0e-9 ||
            std::abs(NormalizeAngle(3.0 * Pi) + Pi) < 1.0e-9,
            "angle normalization wraps repeated turns");
}

static void DirectFrameReviewContracts()
{
    const auto frame = MakeFrame();
    const auto reviewed = ReviewFrame(frame);
    Require(reviewed.Valid,
            "boundary fixture reviews successfully");
    Require(reviewed.Source.Cars.front().Identity.Frame == 100,
            "review preserves source engine frame");
    int validPairs = 0;
    for (const auto& pair : reviewed.Pairs)
    {
        validPairs += pair.Valid ? 1 : 0;
    }
    Require(validPairs == PairCount,
            "review authenticates all fifteen physical pairs");
    Require(reviewed.MinimumConfidence > 0.99,
            "review preserves high source confidence");
    Require(reviewed.MaximumSpeedCmS >= reviewed.MeanSpeedCmS,
            "review maximum speed bounds mean speed");
    Require(reviewed.NearestCenterDistanceCm > 0.0,
            "review measures positive nearest-car distance");
    Require(!reviewed.Source.OfficialRaceResultModifiedByObserver,
            "review never changes official race state");
    Require(!reviewed.Source.EngineCommandIssuedByObserver,
            "review never changes engine controls");
}

static void OneFrameEvidenceAndWindowContracts()
{
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}),
            "single-frame boundary history configures");
    const auto frame = MakeFrame();
    Require(history.Append(frame) == HistoryFault::None,
            "single physical frame enters history");
    const auto window = history.WholeWindow();
    Require(window.Valid && window.FrameCount == 1,
            "single retained frame forms a valid history window");
    Require(window.BeginFrame == window.EndFrame,
            "single-frame window has identical endpoints");
    Require(window.DurationSeconds == 0.0,
            "single-frame window has zero measured duration");
    const auto manifest = BuildEvidenceManifest(history, window);
    Require(manifest.Valid && manifest.FrameCount == 1,
            "single-frame source can still produce evidence manifest");
    Require(manifest.ContinuousFrames && manifest.StableRoster,
            "single-frame evidence is trivially continuous with stable roster");
    Require(manifest.FirstFrameDigest == manifest.LastFrameDigest,
            "single-frame evidence uses same first and last digest");
    Require(manifest.ObserverReadOnly,
            "single-frame evidence remains read-only");
}

static void EmptyAndOutOfRangeContracts()
{
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}),
            "empty boundary history configures");
    Require(history.Empty() && history.Size() == 0,
            "new history is empty");
    Require(!history.WholeWindow().Valid,
            "empty history has no whole window");
    Require(history.OldestFirst(0) == nullptr,
            "empty history has no oldest frame");
    Require(history.NewestFirst(0) == nullptr,
            "empty history has no newest frame");
    Require(history.FindFrame(100) == nullptr,
            "empty history cannot find frame");
    Require(!history.SampleAtClock(10.0).has_value(),
            "empty history cannot seek by clock");
    Require(!history.WindowByIndices(0, 0).Valid,
            "empty history cannot form index window");
    Require(!history.WindowByClock(0.0, 1.0).Valid,
            "empty history cannot form clock window");
}

int main()
{
    CapacityContracts();
    PairIndexIsUniqueAndSymmetric();
    ActorAndSlotLookupContracts();
    AngleSeamContracts();
    DirectFrameReviewContracts();
    OneFrameEvidenceAndWindowContracts();
    EmptyAndOutOfRangeContracts();
    std::cout << "PhysicalRaceTelemetryBoundary OK\n";
}
