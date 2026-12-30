#include "AI/RivalGridStartAdmission.h"

#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;
using State = RivalStartGridState;
using Failure = RivalStartGridFailure;

void Check(bool condition, const char* reason)
{
    if (!condition)
    {
        std::cerr << "RivalGridStartAdmission FAIL: " << reason << '\n';
        std::exit(EXIT_FAILURE);
    }
}

RivalStartGridRequest Request(std::uint64_t frame = 77)
{
    return {frame, {19, 6, PlayerStart, 180.0, {0.0, 0.0}, true}, true, true, true, true};
}

RivalStartGridProof Result(RivalStartGridPermit permit)
{
    return {permit, {28, 9, RivalStart, 180.0, {0.0, 0.0}, true}, 8, true,
            permit.WorldFrame, true};
}
}

int main()
{
    using namespace latebrake;
    {
        RivalGridStartAdmission gate;
        auto human = Request();
        Check(!gate.Open(human).Valid(), "verified Simulation grid requires a real attempt");
        gate.BeginAttempt();
        auto arcade = human;
        arcade.SimulationSelected = false;
        Check(!gate.Open(arcade).Valid() && gate.State() == State::Unobserved,
            "default Arcade path never enters the optional proof flow");
        auto solo = human;
        solo.RivalExpected = false;
        Check(!gate.Open(solo).Valid() && gate.State() == State::Unobserved,
            "solo event cannot get an invented rival");
        auto late = human;
        late.Red = false;
        Check(!gate.Open(late).Valid() && gate.State() == State::Unobserved,
            "no changing placements once official green is recognized");
        auto noDriver = human;
        noDriver.Player.Ready = false;
        Check(!gate.Open(noDriver).Valid() && gate.State() == State::Unobserved,
            "no qualified local driver's pose cannot request optional spawn");
        const auto permit = gate.Open(human);
        Check(permit.Valid() && gate.State() == State::PlacementOpen,
            "original slots are an eligible real pair during red");
        Check(!gate.Open(human).Valid(), "refresh or UI calling twice cannot duplicate placement");
        const auto verified = Result(permit);
        Check(gate.Complete(verified) && gate.State() == State::Verified,
            "fresh engine result, changed pawn revision, actual pose and readiness bind the body");
        Check(!gate.Complete(verified), "same placement proof cannot be consumed twice");
        auto supported = verified.Rival;
        supported.Z = 78.0;
        supported.Pose.Position.X += 21.0;
        ++human.WorldFrame;
        Check(gate.KeepBeforeGreen(human, supported),
            "small real pre-green settling respects certified actor and placement");
        supported.Placement++;
        Check(!gate.KeepBeforeGreen(human, supported) && gate.State() == State::Withheld,
            "a different pre-green placement cannot inherit proof");
        Check(gate.Failure() == Failure::LostPreGreenContinuity,
            "lost continuity is not a player start, gate, or in-race penalty");
        Check(!gate.Open(human).Valid(), "withheld rival cannot retry again before this green");
    }
    {
        RivalGridStartAdmission gate;
        gate.BeginAttempt();
        auto human = Request();
        human.Player.Pose.Position.Y += 105.0;
        Check(!gate.Open(human).Valid() && gate.Failure() == Failure::UnsafeSlot,
            "physically overlapping player near their own mark blocks own-grid rival staging");
        gate.BeginAttempt();
        human = Request();
        human.Player.Pose.Position.X += 165.0;
        Check(!gate.Open(human).Valid() && gate.Failure() == Failure::PlayerOutsideGrid,
            "even a ready pawn in the wrong start pose does not authorize a rival transaction");
    }
    {
        RivalGridStartAdmission gate;
        for (int i = 0; i < 7; ++i)
        {
            gate.BeginAttempt();
            const auto permit = gate.Open(Request(90 + i));
            auto proof = Result(permit);
            Failure expected = Failure::None;
            switch (i)
            {
            case 0: proof.EngineVerified = false; expected = Failure::EngineRejected; break;
            case 1: proof.Rival.Placement = proof.RivalPlacementBefore;
                    expected = Failure::WrongPlacementRevision; break;
            case 2: proof.Rival.Pose.Position.Y += 30.0; expected = Failure::UnverifiedBody; break;
            case 3: proof.Rival.Velocity.X = std::numeric_limits<double>::quiet_NaN();
                    expected = Failure::UnverifiedBody; break;
            case 4: proof.Rival.Actor = 0; expected = Failure::NoRivalActor; break;
            case 5: proof.ProofFrame++; expected = Failure::LatePlacementTransaction; break;
            case 6: proof.StillRed = false; expected = Failure::LatePlacementTransaction; break;
            default: break;
            }
            Check(!gate.Complete(proof) && gate.State() == State::Withheld &&
                  gate.Failure() == expected,
                  "requested move, stale phase, or same-body revision is not physical proof");
        }
    }
    {
        RivalGridStartAdmission gate;
        gate.BeginAttempt();
        const auto old = gate.Open(Request());
        gate.BeginAttempt();
        auto human = Request(150);
        const auto current = gate.Open(human);
        Check(current.Attempt > old.Attempt && !gate.Complete(Result(old)) &&
              gate.State() == State::PlacementOpen,
              "late result from another attempt cannot admit or poison the new one");
        auto valid = Result(current);
        Check(gate.Complete(valid), "actual accepted retry allows a real rival again");
        human.Red = false;
        valid.Rival.Placement += 10;
        valid.Rival.Pose.Position = {0.0, 0.0};
        Check(gate.KeepBeforeGreen(human, valid.Rival),
              "after real green normal racing/recovery is not an admission concern");
    }
    return EXIT_SUCCESS;
}
