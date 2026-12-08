#include "Racecraft/RacecraftMath.h"
#include "Racecraft/RacecraftFrames.h"
#include "Racecraft/CircuitGeometry.h"
#include "Racecraft/RacecraftFrameGate.h"
#include "Racecraft/SurfaceMaterialModel.h"
#include "Racecraft/TireForceModel.h"
#include "Racecraft/BrakeHydraulics.h"
#include "Racecraft/ChassisLoadTransfer.h"
#include "Racecraft/SuspensionForceModel.h"
#include "Racecraft/SteeringKinematics.h"
#include "Racecraft/EngineTorqueModel.h"
#include "Racecraft/GearboxDynamics.h"
#include "Racecraft/DifferentialDynamics.h"
#include "Racecraft/VehicleAerodynamics.h"
#include "Racecraft/VehiclePlanarDynamics.h"
#include "Racecraft/CollisionImpulseModel.h"
#include "Racecraft/VehicleStabilityAssist.h"
#include "Racecraft/VerifiedGateCrossing.h"
#include "Racecraft/RaceClockDirector.h"
#include "Racecraft/RaceStartGridSafety.h"
#include "Racecraft/SmoothRacingLine.h"
#include "Racecraft/CornerSpeedPlanner.h"
#include "Racecraft/AIPathFollowing.h"
#include "Racecraft/PhysicalCarFollowing.h"
#include "Racecraft/AIOvertakePlanner.h"
#include "Racecraft/RaceMarshalFlags.h"
#include "Racecraft/TrackLimitsEvidence.h"
#include "Racecraft/RaceStartLaunchGuard.h"
#include "Racecraft/PitLaneOperations.h"
#include "Racecraft/TireThermalDynamics.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace latebrake::racecraft;

static void Check(bool pass,const char* reason)
{
    if (!pass)
    {
        std::cerr<<"RacecraftExtended FAIL: "<<reason<<'\n';
        std::exit(EXIT_FAILURE);
    }
}
static PhysicalVehicleFrame RealActor(int slot=1,double x=-1500.0)
{
    PhysicalVehicleFrame c;
    c.Identity.Session=101;
    c.Identity.Actor=200+static_cast<std::uint64_t>(slot);
    c.Identity.Slot=slot;
    c.Identity.Frame=10;
    c.Identity.EngineObserved=true;
    c.Identity.BodySimulating=true;
    c.Identity.OriginalTrack=true;
    c.PhysicsQualified=true;
    c.ChassisOnWorldStatic=true;
    c.Chassis.PlanarPose.Position={x,-1800.0};
    c.Chassis.WorldPositionCm={x,-1800.0,145.0};
    c.Chassis.VelocityCmS={1500.0,0.0,0.0};
    c.Track.OnOriginalPavement=true;
    c.Race.EngineGameModeReady=true;
    c.Race.Phase=RacePhase::Green;
    c.Race.ClockSeconds=5.0;
    c.Race.FrameDeltaSeconds=0.016;
    c.TimeSeconds=5.0;
    for (auto& w:c.Wheels)
    {
        w.ContactVerified=true;
        w.PhysicalContact=true;
        w.NormalLoadN=3200.0;
        w.Surface=ContactSurface::Asphalt;
    }
    return c;
}
static void TestRealRoadAndPlans()
{
    const SmoothLineGeometry track=BuildOriginalSmoothLine();
    Check(track.Valid && track.Closed && track.Continuous,
          "eight original straights and corners join continuously");
    Check(track.Pieces.size()==8 &&
          track.TotalLengthCm>10000.0,
          "bounded physical circuit line");
    for (int i=0;i<512;++i)
    {
        const SmoothLineSample sample=SampleSmoothRacingLine(
            track,track.TotalLengthCm*i/512.0);
        Check(sample.Valid && sample.InsideAuthoredRoad,
              "sampled route never leaves original asphalt slabs");
    }
    const auto quality=InspectSmoothRoute(track);
    Check(quality.Valid &&
          quality.FullyInsideOriginalAsphalt,
          "route audit traverses full verified surface");
    const auto projected=ProjectToSmoothRacingLine(
        track,{-1200.0,-1800.0},0.0);
    Check(projected.Qualified && projected.OnPavement,
          "physical starting road projects to line");
    SpeedPlanSource source;
    source.Geometry=track;
    source.StartingDistanceCm=projected.TrackDistanceCm;
    source.ObservedSpeedCmS=1800.0;
    source.MeasuredGripG=1.1;
    source.PhysicalRoadReady=true;
    source.PhysicalTiresReady=true;
    source.PhysicalBrakesReady=true;
    source.RaceGreen=true;
    const SpeedPlanResult plan=BuildCornerSpeedPlan(source);
    Check(plan.Valid && plan.Count>=10 &&
          plan.MaximumPlannedSpeedCmS>0.0,
          "grip-aware backward/forward speed planning");
    const auto advice=ReviewUpcomingSpeed(plan,1900.0,1.0);
    Check(advice.Valid &&
          !advice.ActualVehicleControlled,
          "speed lookahead has no direct Unreal steering authority");
    AIPathInput ai;
    ai.Car=RealActor();
    ai.Course=track;
    ai.SpeedPlan=plan;
    ai.DeltaSeconds=0.016;
    ai.OriginalEnginePhysicsQualified=true;
    ai.EngineRaceRunning=true;
    const auto planned=PlanPhysicalRivalPath(ai);
    Check(planned.Valid &&
          !planned.HasUnrealControlAuthority &&
          planned.ProposedThrottle>=0.0 &&
          planned.ProposedThrottle<=1.0,
          "physical AI plan is bounded and engine-neutral");
}
static void TestVehicleEngineering()
{
    LoadTransferInput load;
    load.DeltaSeconds=0.016;
    load.BodySimulating=true;
    load.OriginalRoadContactMeasured=true;
    const auto loads=EvaluateWheelLoadTransfer(load);
    Check(loads.Valid && loads.LoadConserved &&
          loads.SupportingWheels==4,
          "actual chassis mass and load-transfer conservation");
    FourCornerSuspension dampers;
    Check(dampers.Configure({},{}),
          "front and rear suspension parameters");
    SuspensionFrameInput s;
    s.DeltaSeconds=0.016;
    s.BodyPhysicsReady=true;
    s.EngineWheelSensorsReady=true;
    s.CompressionCm.fill(12.0);
    s.NormalLoadN.fill(3200.0);
    s.ContactVerified.fill(true);
    Check(dampers.Step(s,268.0,160.0,158.0).Valid,
          "four-corner spring and dampers");
    SteeringObservation steering;
    steering.DriverRequest=0.2;
    steering.SpeedCmS=1300.0;
    steering.DeltaSeconds=0.016;
    steering.PhysicalSteeringReady=true;
    steering.EngineQualified=true;
    steering.OriginalTrack=true;
    const auto rack=EvaluateSteering(steering,{},0.0);
    Check(rack.Valid && rack.AckermannQualified,
          "bounded steering rack and Ackermann angles");
    EngineTorqueEvaluator engine;
    Check(engine.Configure(DefaultTouringEngine()),
          "nine-point touring engine curve");
    EngineFrameInput input;
    input.DeltaSeconds=0.016;
    input.PedalThrottle=0.7;
    input.ExternalEngineSpeedRpm=4000.0;
    input.MeasuredEngineTemperatureC=95.0;
    input.OriginalEngineObservation=true;
    input.EnginePhysicalReadoutAvailable=true;
    Check(engine.Step(input).Valid,
          "physical RPM / throttle engine torque");
    GearboxController gearbox;
    Check(gearbox.Configure({}),
          "automatic and manual gear validation");
    GearboxObservation transmission;
    transmission.DeltaSeconds=0.016;
    transmission.EngineRpm=4000.0;
    transmission.EngineTorqueNm=200.0;
    transmission.ObservedGear=2;
    transmission.RequestedGear=2;
    transmission.EngineRunning=true;
    transmission.PhysicalGearReadoutReady=true;
    transmission.EngineQualified=true;
    Check(gearbox.Step(transmission).Valid,
          "physical gear observation and wheel-torque estimate");
    DifferentialController differential;
    Check(differential.Configure({}),
          "clutch plate LSD parameter validation");
    DifferentialInput diff;
    diff.DeltaSeconds=0.016;
    diff.InputTorqueNm=350.0;
    diff.LeftNormalLoadN=3200.0;
    diff.RightNormalLoadN=3200.0;
    diff.PhysicalWheelSpeedVerified=true;
    diff.OriginalEngineQualified=true;
    Check(differential.Step(diff).Valid,
          "load-dependent differential torque split");
    ActiveAerodynamicController aero;
    Check(aero.Configure({}),
          "drag and downforce model parameters");
    AeroObservation air;
    air.DeltaSeconds=0.016;
    air.VehicleVelocityCmS={3000.0,0.0};
    air.OriginalVehicleObserved=true;
    air.AeroBodyPhysicallyPresent=true;
    const auto force=aero.Step(air);
    Check(force.Valid &&
          force.TotalDownforceN>=0.0 &&
          !force.AuthoritativeChaosForce,
          "real-input air drag does not claim Chaos forces");
}
static GearboxObservation QualifiedGearboxFrame(int gear)
{
    GearboxObservation frame;
    frame.ObservedGear = gear;
    frame.RequestedGear = gear;
    frame.EngineRpm = 4000.0;
    frame.EngineTorqueNm = 200.0;
    frame.DeltaSeconds = 0.02;
    frame.EngineRunning = true;
    frame.PhysicalGearReadoutReady = true;
    frame.EngineQualified = true;
    return frame;
}

static void TestClutchEnergyAndShiftProtection()
{
    GearboxParameters manual;
    manual.Automatic = false;
    GearboxController gearbox;
    Check(gearbox.Configure(manual), "manual gearbox configuration");
    auto frame = QualifiedGearboxFrame(-1);
    const double reverseRatio = GearRatio(manual.Ratios, -1);
    frame.EstimatedDrivenWheelRpm = frame.EngineRpm / reverseRatio;
    auto output = gearbox.Step(frame);
    Check(output.Valid && output.WheelTorqueNm < 0.0 &&
          output.SlipPowerWatts < 1.0e-9 &&
          !output.ActualGearAuthority,
          "synchronous reverse delivers signed wheel torque without clutch heat");

    gearbox.Reset();
    frame = QualifiedGearboxFrame(0);
    output = gearbox.Step(frame);
    Check(output.Valid && output.WheelTorqueNm == 0.0 &&
          output.ClutchEngagement == 0.0 && output.ClutchHeatJ == 0.0 &&
          CalculateClutchSlipPower(4000.0, 200.0, 0.0, 200.0) == 0.0,
          "neutral has no torque path, including in the standalone helper");

    frame = QualifiedGearboxFrame(2);
    frame.EstimatedDrivenWheelRpm = 300.0;
    gearbox.Reset();
    const auto cool = gearbox.Step(frame);
    gearbox.Reset();
    frame.MeasuredClutchTemperatureC = manual.ClutchOverheatCriticalC;
    const auto hot = gearbox.Step(frame);
    const double torqueAtClutch = hot.WheelTorqueNm /
        (hot.EffectiveRatio * hot.GearboxEfficiency);
    const double expectedHeat = std::abs(
        (frame.EngineRpm - frame.EstimatedDrivenWheelRpm * hot.EffectiveRatio) *
        (TwoPi / 60.0) * torqueAtClutch * frame.DeltaSeconds);
    Check(cool.Valid && hot.Valid && hot.Overheated &&
          std::abs(hot.WheelTorqueNm / cool.WheelTorqueNm - 0.35) < 1.0e-12 &&
          std::abs(hot.ClutchHeatJ - expectedHeat) < 1.0e-10 &&
          std::abs(hot.ClutchHeatJ / cool.ClutchHeatJ - 0.35) < 1.0e-12,
          "clutch fade scales both delivered torque and dissipated energy");

    for (std::uint32_t i = 0; i < 4096; ++i)
    {
        const double engine = 450.0 + static_cast<double>(i % 97) * 83.0;
        const double wheel = -1000.0 + static_cast<double>(i % 61) * 33.0;
        const double ratio = 0.5 + static_cast<double>(i % 31) * 0.4;
        const double torque = -400.0 + static_cast<double>(i % 23) * 36.0;
        const long double expected = std::abs(
            (static_cast<long double>(engine) -
             static_cast<long double>(wheel) * ratio) *
            (static_cast<long double>(TwoPi) / 60.0L) * torque);
        const double forward = CalculateClutchSlipPower(engine, wheel, ratio, torque);
        const double reverse = CalculateClutchSlipPower(engine, -wheel, -ratio, torque);
        Check(forward >= 0.0 && forward == reverse &&
              std::abs(static_cast<long double>(forward) - expected) <=
                  1.0e-11L * (1.0L + expected),
              "signed slip matches reference in forward and mirrored reverse");
    }

    Check(gearbox.Configure({}), "automatic gearbox configuration");
    frame = QualifiedGearboxFrame(2);
    frame.EngineRpm = 1900.0;
    frame.EstimatedDrivenWheelRpm = 800.0;
    output = gearbox.Step(frame);
    Check(output.Valid && output.UnsafeCouplingRequested &&
          !output.ShiftInProgress && output.CommandedGear == 2 &&
          gearbox.StateSnapshot().RejectedShifts == 1,
          "automatic downshift vetoes ratio-projected over-rev");

    frame.EstimatedDrivenWheelRpm = 100.0;
    for (int i = 0; i < 35; ++i)
    {
        output = gearbox.Step(frame);
        frame.ObservedGear = output.CommandedGear;
    }
    Check(output.Valid && output.CommandedGear == 1 &&
          gearbox.StateSnapshot().Downshifts == 1 &&
          gearbox.StateSnapshot().Upshifts == 0,
          "safe forward downshift counts using the latched origin and destination");

    Check(gearbox.Configure(manual), "qualified pending shift configuration");
    frame = QualifiedGearboxFrame(2);
    frame.RequestedGear = 1;
    frame.EstimatedDrivenWheelRpm = 100.0;
    output = gearbox.Step(frame);
    Check(output.ShiftInProgress, "safe shift begins");
    frame.RequestedGear = 2;
    frame.EstimatedDrivenWheelRpm = 800.0;
    output = gearbox.Step(frame);
    Check(output.Valid && output.UnsafeCouplingRequested &&
          output.Phase == GearboxPhase::Fault && output.CommandedGear == 0 &&
          output.WheelTorqueNm == 0.0 && output.ClutchHeatJ == 0.0,
          "latched shift faults open if wheel acceleration makes coupling unsafe");

    manual.ManualShiftMaximumSpeedCmS = 1000.0;
    Check(gearbox.Configure(manual), "manual speed gate configuration");
    frame = QualifiedGearboxFrame(2);
    frame.RequestedGear = 1;
    frame.MeasuredVehicleSpeedCmS = -1100.0;
    output = gearbox.Step(frame);
    Check(output.Valid && output.UnsafeCouplingRequested &&
          output.CommandedGear == 2,
          "manual speed gate uses speed magnitude, not direction");
    frame.RequestedGear = 0;
    output = gearbox.Step(frame);
    Check(output.Valid && !output.UnsafeCouplingRequested,
          "requesting neutral is exempt from the coupling gate");

    manual.MaximumCoupledEngineRpm = std::numeric_limits<double>::quiet_NaN();
    Check(!gearbox.Configure(manual), "nonfinite coupling threshold rejected");
    manual.MaximumCoupledEngineRpm = 8500.0;
    manual.ClutchOverheatCriticalC = manual.ClutchOverheatStartC;
    Check(!gearbox.Configure(manual), "degenerate clutch fade bounds rejected");
    manual.ClutchOverheatCriticalC = 240.0;
    manual.Ratios.FinalDrive = std::numeric_limits<double>::max();
    Check(!gearbox.Configure(manual), "overflowing overall ratios rejected");
}
static void TestTrafficSafetyAndEvidence()
{
    FollowingObservation input;
    input.Self.Identity=RealActor(1).Identity;
    input.Self.Pose={{-1700.0,-1800.0},0.0};
    input.Self.VelocityCmS={2000.0,0.0};
    input.OpponentCount=1;
    input.Opponents[0]=input.Self;
    input.Opponents[0].Identity=RealActor(0).Identity;
    input.Opponents[0].Pose.Position={-650.0,-1800.0};
    input.Opponents[0].VelocityCmS={300.0,0.0};
    input.DeltaSeconds=0.016;
    input.ProposedThrottle=0.85;
    input.EnginePhysicsQualified=true;
    input.RaceRunning=true;
    const auto closingThreat=EvaluateFollowingThreat(
        input.Self,input.Opponents[0],{});
    Check(closingThreat.Valid &&
          std::abs(closingThreat.RelativeForwardSpeedCmS+1700.0)<1.0e-9 &&
          std::abs(closingThreat.ClosingSpeedCmS-1700.0)<1.0e-9 &&
          closingThreat.PhysicallyClosing,
          "slower leading car has negative relative speed and positive closing speed");
    auto fasterLeader=input.Opponents[0];
    fasterLeader.VelocityCmS={2600.0,0.0};
    const auto openingThreat=EvaluateFollowingThreat(
        input.Self,fasterLeader,{});
    Check(openingThreat.Valid &&
          std::abs(openingThreat.RelativeForwardSpeedCmS-600.0)<1.0e-9 &&
          openingThreat.ClosingSpeedCmS==0.0 &&
          !openingThreat.PhysicallyClosing,
          "faster leading car has positive relative speed and no closing risk");
    const auto follow=RestrictPhysicalCarFollowing(input);
    Check(follow.Valid &&
          follow.ProposedThrottle<=input.ProposedThrottle &&
          follow.VerifiedOpponents==1,
          "one actual slower car limits rival throttle");
    auto unrelatedSession=input.Opponents[0];
    ++unrelatedSession.Identity.Session;
    Check(!EvaluateFollowingThreat(
            input.Self,unrelatedSession,{}).Valid,
          "following cannot trust a rival from another race session");
    FollowingParameters crossSessionSettings;
    crossSessionSettings.RequireSameSession=false;
    Check(EvaluateFollowingThreat(
            input.Self,unrelatedSession,crossSessionSettings).Valid,
          "cross-session diagnostics require explicit opt-in");
    FollowingParameters invalidSettings;
    invalidSettings.RecoveryHazardHoldSeconds=-0.25;
    Check(!ValidFollowingParameters(invalidSettings) &&
          !EvaluateFollowingThreat(
              input.Self,input.Opponents[0],invalidSettings).Valid,
          "negative emergency safety hold is invalid");
    invalidSettings={};
    invalidSettings.LaneWidthCm=0.0;
    Check(!ValidFollowingParameters(invalidSettings),
          "missing physical lane geometry is rejected");
    invalidSettings={};
    invalidSettings.ClosingSeverityGain=0.0;
    Check(!ValidFollowingParameters(invalidSettings),
          "closing risk cannot silently be disabled");
    invalidSettings={};
    invalidSettings.MaximumRelativeVelocityCmS=1000.0;
    Check(ValidFollowingParameters(invalidSettings) &&
          !EvaluateFollowingThreat(
              input.Self,input.Opponents[0],invalidSettings).Valid,
          "out-of-envelope closing speed fails closed");
    invalidSettings={};
    invalidSettings.MaximumRelativeVelocityCmS=0.0;
    Check(!ValidFollowingParameters(invalidSettings),
          "nonpositive relative velocity limit rejected");
    auto laneNeighbor=input.Opponents[0];
    laneNeighbor.Pose.Position.Y+=300.0;
    FollowingParameters narrowLane;
    narrowLane.LaneWidthCm=200.0;
    Check(EvaluateFollowingThreat(
              input.Self,laneNeighbor,{}).SameLane &&
          !EvaluateFollowingThreat(
              input.Self,laneNeighbor,narrowLane).SameLane,
          "lane-width setting changes which physical vehicles interact");

    // Front-only following: a same-lane car behind our rear bumper is NOT
    // an imminent forward collision. Previously a rear car only 4.5 m
    // behind produced a negative front body gap and full emergency brake.
    auto rearTraffic=input;
    rearTraffic.Opponents[0].Pose.Position={-2150.0,-1800.0};
    const auto rearThreat=EvaluateFollowingThreat(
        rearTraffic.Self,rearTraffic.Opponents[0],{});
    Check(rearThreat.Valid && rearThreat.SameLane &&
          rearThreat.RearProximity && !rearThreat.ForwardInteraction &&
          !rearThreat.PhysicallyClosing &&
          !rearThreat.StopImmediately &&
          rearThreat.ClosingSpeedCmS==0.0 &&
          std::abs(rearThreat.RearClearanceCm-10.0)<1.0e-9,
          "nearby rear bumper is observed but not a front braking threat");
    const auto rearSafe=RestrictPhysicalCarFollowing(rearTraffic);
    Check(rearSafe.Valid && rearSafe.VerifiedOpponents==1 &&
          rearSafe.SameLaneOpponents==1 &&
          rearSafe.RearProximityOpponents==1 &&
          rearSafe.ForwardOpponents==0 &&
          rearSafe.ClosingOpponents==0 &&
          !rearSafe.EmergencyBrake &&
          rearSafe.ProposedThrottle==rearTraffic.ProposedThrottle &&
          rearSafe.ProposedBrake==rearTraffic.ProposedBrake &&
          std::isinf(rearSafe.MinimumTimeToContactSeconds) &&
          std::isinf(rearSafe.NearestLongitudinalGapCm) &&
          std::abs(rearSafe.NearestRearClearanceCm-10.0)<1.0e-9 &&
          rearSafe.Limiting.Slot==-1,
          "rear traffic cannot forge zero front TTC or a limiting car");
    rearTraffic.Opponents[0].Pose.Position={-1780.0,-1800.0};
    const auto rearOverlap=RestrictPhysicalCarFollowing(rearTraffic);
    Check(rearOverlap.Valid && !rearOverlap.EmergencyBrake &&
          rearOverlap.ForwardOpponents==0 &&
          rearOverlap.NearestRearClearanceCm<0.0,
          "rear-body overlap remains a diagnostic, not forward brake authority");
    rearTraffic.Opponents[0].Pose.Position={-2600.0,-1800.0};
    const auto farRear=RestrictPhysicalCarFollowing(rearTraffic);
    Check(farRear.Valid && farRear.RearProximityOpponents==0 &&
          farRear.ForwardOpponents==0 &&
          std::isinf(farRear.NearestRearClearanceCm) &&
          !farRear.EmergencyBrake,
          "rearward telemetry range limits only review, not driving controls");

    // A genuine ahead overlap still requires emergency braking. A distant
    // forward car, or one outside the measured lane, must not trigger it.
    auto forwardOverlap=input;
    forwardOverlap.Opponents[0].Pose.Position={-1600.0,-1800.0};
    const auto overlap=RestrictPhysicalCarFollowing(forwardOverlap);
    Check(overlap.Valid && overlap.ForwardOpponents==1 &&
          overlap.EmergencyBrake && overlap.ProposedBrake==1.0 &&
          overlap.ProposedThrottle==0.0,
          "front physical overlap keeps conservative emergency brake");
    auto distantAhead=input;
    distantAhead.Opponents[0].Pose.Position={7000.0,-1800.0};
    const auto distant=RestrictPhysicalCarFollowing(distantAhead);
    Check(distant.Valid && distant.ForwardOpponents==0 &&
          !distant.EmergencyBrake &&
          std::isinf(distant.MinimumTimeToContactSeconds),
          "distant source actor cannot become a zero-time front collision");
    auto nextLane=input;
    nextLane.Opponents[0].Pose.Position={-1600.0, -900.0};
    const auto lateral=RestrictPhysicalCarFollowing(nextLane);
    Check(lateral.Valid && lateral.SameLaneOpponents==0 &&
          lateral.ForwardOpponents==0 && !lateral.EmergencyBrake,
          "laterally separated actor does not restrict front following");

    // A full five-opponent roster may mix an ahead hazard and several
    // non-forward actors without allowing rear diagnostics to dominate
    // the actual limiting forward brake decision.
    auto five=input;
    five.OpponentCount=5;
    constexpr std::array<int,5> slots{{0,2,3,4,5}};
    for (int i=0;i<5;++i)
    {
        five.Opponents[static_cast<std::size_t>(i)]=input.Opponents[0];
        five.Opponents[static_cast<std::size_t>(i)].Identity=
            RealActor(slots[static_cast<std::size_t>(i)]).Identity;
        five.Opponents[static_cast<std::size_t>(i)].Pose.Position={
            -2150.0-i*900.0,-1800.0};
    }
    five.Opponents[3].Pose.Position={-1600.0,-1800.0};
    const auto mixed=RestrictPhysicalCarFollowing(five);
    Check(mixed.Valid && mixed.VerifiedOpponents==5 &&
          mixed.RearProximityOpponents==1 &&
          mixed.ForwardOpponents==1 &&
          mixed.Limiting.Slot==4 &&
          mixed.EmergencyBrake &&
          mixed.ProposedBrake==1.0,
          "real forward hazard dominates five-car rear/ahead traffic");
    five.Opponents[3].Pose.Position={-7000.0,-1800.0};
    const auto allRear=RestrictPhysicalCarFollowing(five);
    Check(allRear.Valid && allRear.VerifiedOpponents==5 &&
          allRear.ForwardOpponents==0 &&
          !allRear.EmergencyBrake && allRear.Limiting.Slot==-1,
          "five safely separated rear cars never trigger false braking");

    // Subtraction of extreme but individually finite coordinates can
    // overflow to infinity and must fail before authorizing geometry.
    auto extreme=input;
    extreme.Self.Pose.Position.X=1.0e308;
    extreme.Opponents[0].Pose.Position.X=-1.0e308;
    Check(!EvaluateFollowingThreat(
              extreme.Self,extreme.Opponents[0],{}).Valid &&
          !RestrictPhysicalCarFollowing(extreme).Valid,
          "overflowed relative world displacement fails closed");
    FollowingObservation safeFollow=input;
    safeFollow.Opponents[0].VelocityCmS={2200.0,0.0};
    safeFollow.Opponents[0].Pose.Position={-100.0,-1800.0};
    safeFollow.ProposedThrottle=0.5;
    PhysicalFollowingSupervisor supervisor;
    Check(supervisor.Configure({}),
          "physical following supervisor configuration");
    const auto firstSafe=supervisor.Step(safeFollow);
    ++safeFollow.Self.Identity.Frame;
    ++safeFollow.Opponents[0].Identity.Frame;
    const auto secondSafe=supervisor.Step(safeFollow);
    Check(firstSafe.Valid && secondSafe.Valid &&
          !firstSafe.HoldingForRosterChange &&
          !secondSafe.HoldingForRosterChange,
          "stable roster does not invent a safety hold");
    ++safeFollow.Self.Identity.Frame;
    ++safeFollow.Opponents[0].Identity.Frame;
    safeFollow.Opponents[0].Identity.Actor+=100;
    const auto rosterSwap=supervisor.Step(safeFollow);
    Check(rosterSwap.Valid &&
          rosterSwap.HoldingForRosterChange &&
          rosterSwap.ProposedThrottle==0.0 &&
          rosterSwap.ProposedBrake==1.0,
          "changed verified actor triggers fail-safe hold");
    Check(!supervisor.Step(safeFollow).Valid &&
          supervisor.RejectedFrames()==1 &&
          !supervisor.Snapshot().Valid,
          "repeated physical observation cannot reuse a throttle decision");
    auto reverseFrame=safeFollow;
    --reverseFrame.Self.Identity.Frame;
    --reverseFrame.Opponents[0].Identity.Frame;
    Check(!supervisor.Step(reverseFrame).Valid &&
          supervisor.RejectedFrames()==2,
          "out-of-order observation cannot count as a recovery frame");
    ++safeFollow.Self.Identity.Frame;
    ++safeFollow.Opponents[0].Identity.Frame;
    Check(supervisor.Step(safeFollow).Valid,
          "fresh verified frame recovers without restoring stale throttle");
    auto staleRival=safeFollow;
    --staleRival.Opponents[0].Identity.Frame;
    Check(!RestrictPhysicalCarFollowing(staleRival).Valid,
          "old rival frame cannot falsely clear traffic");
    staleRival=safeFollow;
    ++staleRival.Opponents[0].Identity.SessionRevision;
    Check(!RestrictPhysicalCarFollowing(staleRival).Valid,
          "cross-recovery rival cannot qualify traffic");
    input.Opponents[0].Identity.Actor=
        input.Self.Identity.Actor;
    Check(!RestrictPhysicalCarFollowing(input).Valid,
          "fabricated duplicate actor is rejected");
    PhysicalRaceMarshal marshal;
    Check(marshal.Configure({}) &&
          marshal.BeginSession(101,0),
          "session-bound race marshal");
    FlagZone zone;
    zone.Flag=RaceFlag::LocalYellow;
    zone.Source=FlagSource::OriginalRaceDirector;
    zone.Session=101;
    zone.EventOrdinal=1;
    zone.BeginTrackDistanceCm=1000.0;
    zone.EndTrackDistanceCm=3000.0;
    zone.ExpiresAtRaceClockSeconds=25.0;
    zone.OriginalCircuitConfirmed=true;
    zone.RaceDirectorAuthorized=true;
    zone.PhysicalIncidentValidated=true;
    Check(marshal.SubmitFlag(zone),
          "real-incident yellow zone accepted");
    const auto flags=marshal.At(1500.0,1);
    Check(flags.Valid && flags.NoOvertake &&
          flags.ThrottleCeiling<1.0 &&
          !flags.ActualRaceDirectorModified,
          "yellow restriction is read-only");
    TrackLimitObservation limits;
    limits.Identity=RealActor().Identity;
    limits.ChassisPose={{-1400.0,-1800.0},0.0};
    limits.PlanarVelocityCmS={1500.0,0.0};
    limits.DeltaSeconds=0.016;
    limits.ActiveRaceClockSeconds=5.0;
    limits.WheelContactVerified.fill(true);
    limits.WheelContactPositionCm.fill({-1400.0,-1800.0});
    TrackLimitsMonitor limitMonitor;
    Check(limitMonitor.Configure({}),
          "track-limit observation policy");
    Check(limitMonitor.Observe(limits).Valid &&
          limitMonitor.OffroadEpisodes()==0,
          "legitimate asphalt is not a penalty");
    PitLaneObservation pit;
    pit.Car=RealActor(1,0.0);
    pit.Car.Chassis.PlanarPose.Position={0.0,-1300.0};
    pit.Car.Track.OnOriginalPavement=true;
    pit.DeltaSeconds=0.016;
    pit.MeasuredPlanarSpeedCmS=180.0;
    pit.OriginalPitBayCollisionVerified=true;
    pit.PitLanePhysicallyPresent=true;
    const auto reviewed=EvaluatePitLaneApproach(pit);
    Check(reviewed.Valid && reviewed.InOriginalServiceBay &&
          !reviewed.TrueRacePitRulesApplied,
          "original pit bay speed and service eligibility review");
}
static void TestContactAndThermalIntegrity()
{
    CollisionObservation collision;
    collision.A.ActorToken=1;
    collision.B.ActorToken=2;
    collision.A.RealRigidBodyVerified=true;
    collision.B.RealRigidBodyVerified=true;
    collision.A.PositionCm={0.0,0.0};
    collision.B.PositionCm={400.0,0.0};
    collision.A.VelocityCmS={500.0,0.0};
    collision.B.VelocityCmS={0.0,0.0};
    collision.WorldContactPointCm={200.0,0.0};
    collision.WorldContactNormal={1.0,0.0};
    collision.DeltaSeconds=0.016;
    collision.OriginalEngineContactReported=true;
    const auto result=ResolveMeasuredCollision(collision);
    Check(result.Valid && result.EngineContactVerified &&
          !result.PhysicallyResolvedByChaos,
          "source contact impulse review is not a Chaos impulse");
    TireThermalInput thermal;
    thermal.Wheel.ContactVerified=true;
    thermal.Wheel.PhysicalContact=true;
    thermal.Wheel.NormalLoadN=3200.0;
    thermal.Forces.Valid=true;
    thermal.Compound=TireCompound::Medium;
    thermal.DeltaSeconds=0.016;
    thermal.PhysicalContactConfirmed=true;
    thermal.OriginalEngineTireSensorReady=true;
    const auto heat=IntegrateTireThermal(
        thermal,TireThermalState{});
    Check(heat.Valid && heat.WheelSensorTrusted &&
          !heat.AppliedToActualTire &&
          heat.TreadDepthRemainingMm>0.0,
          "core/surface tire temperature and tread review");
    const auto invalid=IntegrateTireThermal(
        TireThermalInput{},TireThermalState{});
    Check(!invalid.Valid,
          "missing physical tire sensors fail closed");
}
int main()
{
    TestRealRoadAndPlans();
    TestVehicleEngineering();
    TestClutchEnergyAndShiftProtection();
    TestTrafficSafetyAndEvidence();
    TestContactAndThermalIntegrity();
    std::cout<<"Extended physical racecraft tests passed.\n";
    return EXIT_SUCCESS;
}
