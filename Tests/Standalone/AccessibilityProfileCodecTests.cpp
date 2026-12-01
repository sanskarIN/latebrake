#include "Accessibility/AccessibilityPreferences.h"
#include "Accessibility/ProfileCodec.h"
#include "Accessibility/ProfileMigration.h"
#include "AccessibilityTestSupport.h"

#include <cstring>
#include <limits>

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    ControlProfile profile = ProfileWithGamepadBindings();
    Require(profile.SetName("Wheel + Pad"), "profile named");
    profile.haptics.masterStrength = 0.75;
    profile.haptics.engineStrength = 0.4;
    profile.haptics.impactStrength = 0.9;
    profile.haptics.roadStrength = 0.3;
    profile.readability = HighReadabilityPreset();
    profile.motion = PresetMotionComfort(MotionComfortPreset::Reduced);
    profile.assists.steering = AssistMode::Gentle;
    profile.assists.steeringStrength = 0.2;
    profile.assists.braking = AssistMode::Moderate;
    profile.assists.brakeSupport = 0.4;
    Require(CanActivateProfile(profile), "source profile valid");

    const auto snapshot = EncodeProfileSnapshot(profile);
    Require(snapshot.header.magic == ProfileSnapshotMagic, "snapshot magic");
    Require(snapshot.header.schema == CurrentControlProfileVersion, "snapshot schema");
    Require(snapshot.header.bindingCount == profile.bindings.Size(), "binding count stored");
    Require(snapshot.header.calibrationCount == profile.calibrationCount,
            "calibration count stored");
    Require(snapshot.header.checksum != 0, "snapshot checksum created");
    Require(SnapshotEnvelopeValid(snapshot), "snapshot envelope valid");

    ControlProfile decoded;
    Require(DecodeProfileSnapshot(snapshot, decoded), "snapshot decoded");
    Require(decoded.name == profile.name, "name roundtrip");
    Require(decoded.revision == profile.revision, "revision roundtrip");
    Require(decoded.bindings.Size() == profile.bindings.Size(), "bindings roundtrip");
    Require(decoded.calibrationCount == profile.calibrationCount,
            "calibration roundtrip");
    Require(decoded.haptics.masterStrength == profile.haptics.masterStrength,
            "haptics roundtrip");
    Require(decoded.readability.textScale == profile.readability.textScale,
            "readability roundtrip");
    Require(decoded.motion.preset == profile.motion.preset, "motion roundtrip");
    Require(decoded.assists.steering == profile.assists.steering,
            "steering assist roundtrip");
    Require(decoded.assists.braking == profile.assists.braking,
            "brake assist roundtrip");
    Require(decoded.preferredDevice == profile.preferredDevice,
            "preferred device roundtrip");
    Require(CanActivateProfile(decoded), "decoded profile valid");

    for (std::size_t i = 0; i < profile.bindings.Size(); ++i)
    {
        const auto* left = profile.bindings.At(i);
        const auto* right = decoded.bindings.At(i);
        Require(left && right, "roundtrip binding exists");
        Require(left->action == right->action, "roundtrip action");
        Require(left->context == right->context, "roundtrip context");
        Require(left->signal == right->signal, "roundtrip signal");
        Require(left->inverted == right->inverted, "roundtrip inversion");
        Require(left->scale == right->scale, "roundtrip scale");
    }

    ProfileSnapshot corrupt = snapshot;
    corrupt.name[0] = 'X';
    Require(!SnapshotEnvelopeValid(corrupt), "payload corruption detected");
    Require(!DecodeProfileSnapshot(corrupt, decoded), "corrupt payload denied");

    corrupt = snapshot;
    corrupt.header.magic ^= 1u;
    corrupt.header.checksum = ComputeSnapshotChecksum(corrupt);
    Require(!SnapshotEnvelopeValid(corrupt), "wrong magic denied");

    corrupt = snapshot;
    corrupt.header.bindingCount = MaximumBindings + 1;
    corrupt.header.checksum = ComputeSnapshotChecksum(corrupt);
    Require(!SnapshotEnvelopeValid(corrupt), "oversize binding count denied");

    corrupt = snapshot;
    corrupt.header.calibrationCount = 5;
    corrupt.header.checksum = ComputeSnapshotChecksum(corrupt);
    Require(!SnapshotEnvelopeValid(corrupt), "oversize calibration count denied");

    corrupt = snapshot;
    corrupt.bindings[0].action = static_cast<std::uint16_t>(ControlAction::Count);
    corrupt.header.checksum = ComputeSnapshotChecksum(corrupt);
    Require(SnapshotEnvelopeValid(corrupt), "envelope does not inspect semantic action");
    Require(!DecodeProfileSnapshot(corrupt, decoded), "semantic invalid action denied");

    corrupt = snapshot;
    corrupt.bindings[1] = corrupt.bindings[0];
    corrupt.header.checksum = ComputeSnapshotChecksum(corrupt);
    Require(!DecodeProfileSnapshot(corrupt, decoded), "duplicate binding denied");

    corrupt = snapshot;
    corrupt.preferences.haptics[0] = std::numeric_limits<double>::quiet_NaN();
    corrupt.header.checksum = ComputeSnapshotChecksum(corrupt);
    Require(!DecodeProfileSnapshot(corrupt, decoded), "invalid haptic value denied");

    ControlProfile invalid = profile;
    invalid.bindings.RemoveAction(ControlAction::Brake);
    const auto invalidSnapshot = EncodeProfileSnapshot(invalid);
    Require(invalidSnapshot.header.checksum == 0, "invalid profile encodes empty snapshot");

    auto old = profile;
    old.version = 2;
    old.assists = {};
    old.preferredDevice = InputDeviceKind::Gamepad;
    Require(MigrateControlProfile(old) == MigrationResult::Migrated, "v2 migration");
    Require(old.version == CurrentControlProfileVersion, "v2 reaches current schema");

    return EXIT_SUCCESS;
}
