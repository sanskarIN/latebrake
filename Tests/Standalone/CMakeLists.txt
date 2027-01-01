cmake_minimum_required(VERSION 3.16)
project(LatebrakePortableTests LANGUAGES CXX)

enable_testing()

# Portable virtual cyclic friction profile research.
add_executable(latebrake_cyclic_friction_profile_tests CyclicFrictionProfileResearchTests.cpp)
target_include_directories(latebrake_cyclic_friction_profile_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_cyclic_friction_profile_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_cyclic_friction_profile_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_cyclic_friction_profile_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CyclicFrictionProfileResearch COMMAND latebrake_cyclic_friction_profile_tests)

# Portable virtual cyclic friction envelope research.
add_executable(latebrake_cyclic_friction_envelope_tests CyclicFrictionEnvelopeResearchTests.cpp)
target_include_directories(latebrake_cyclic_friction_envelope_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_cyclic_friction_envelope_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_cyclic_friction_envelope_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_cyclic_friction_envelope_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CyclicFrictionEnvelopeResearch COMMAND latebrake_cyclic_friction_envelope_tests)

# Portable render-only committed snapshot interpolation research.
add_executable(latebrake_render_snapshot_interpolation_research_tests RenderSnapshotInterpolationResearchTests.cpp)
target_include_directories(latebrake_render_snapshot_interpolation_research_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_render_snapshot_interpolation_research_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_render_snapshot_interpolation_research_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_render_snapshot_interpolation_research_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RenderSnapshotInterpolationResearch COMMAND latebrake_render_snapshot_interpolation_research_tests)

# Portable offline parallel scenario and simulation energy audit research.
find_package(Threads REQUIRED)
add_executable(latebrake_parallel_energy_audit_research_tests ParallelEnergyAuditResearchTests.cpp)
target_include_directories(latebrake_parallel_energy_audit_research_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_parallel_energy_audit_research_tests PRIVATE cxx_std_20)
target_link_libraries(latebrake_parallel_energy_audit_research_tests PRIVATE Threads::Threads)
if (MSVC)
    target_compile_options(latebrake_parallel_energy_audit_research_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_parallel_energy_audit_research_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ParallelEnergyAuditResearch COMMAND latebrake_parallel_energy_audit_research_tests)

# Portable coupled tire thermomechanical chassis research.
add_executable(latebrake_thermomechanical_chassis_research_tests ThermoMechanicalChassisResearchTests.cpp)
target_include_directories(latebrake_thermomechanical_chassis_research_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_thermomechanical_chassis_research_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_thermomechanical_chassis_research_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_thermomechanical_chassis_research_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ThermoMechanicalChassisResearch COMMAND latebrake_thermomechanical_chassis_research_tests)

# Portable tire thermal network research.
add_executable(latebrake_tire_thermal_network_research_tests TireThermalNetworkResearchTests.cpp)
target_include_directories(latebrake_tire_thermal_network_research_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_tire_thermal_network_research_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_tire_thermal_network_research_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_tire_thermal_network_research_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME TireThermalNetworkResearch COMMAND latebrake_tire_thermal_network_research_tests)

# Portable fixed-step fleet collision integration.
add_executable(latebrake_collision_fleet_research_tests CollisionFleetResearchTests.cpp)
target_include_directories(latebrake_collision_fleet_research_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_collision_fleet_research_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_collision_fleet_research_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_collision_fleet_research_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CollisionFleetResearch COMMAND latebrake_collision_fleet_research_tests)

# Portable continuous disk collision research.
add_executable(latebrake_continuous_disk_collision_research_tests ContinuousDiskCollisionResearchTests.cpp)
target_include_directories(latebrake_continuous_disk_collision_research_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_continuous_disk_collision_research_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_continuous_disk_collision_research_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_continuous_disk_collision_research_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ContinuousDiskCollisionResearch COMMAND latebrake_continuous_disk_collision_research_tests)

# Portable vehicle/track surface coupling research.
add_executable(latebrake_fleet_surface_coupling_research_tests FleetSurfaceCouplingResearchTests.cpp)
target_include_directories(latebrake_fleet_surface_coupling_research_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_fleet_surface_coupling_research_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_fleet_surface_coupling_research_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_fleet_surface_coupling_research_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME FleetSurfaceCouplingResearch COMMAND latebrake_fleet_surface_coupling_research_tests)

# Portable fixed-tick fleet integration research, no native game authority.
add_executable(latebrake_fixed_tick_fleet_research_tests FixedTickFleetResearchTests.cpp)
target_include_directories(latebrake_fixed_tick_fleet_research_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_fixed_tick_fleet_research_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_fixed_tick_fleet_research_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_fixed_tick_fleet_research_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME FixedTickFleetResearch COMMAND latebrake_fixed_tick_fleet_research_tests)

# Portable shared-chassis contact impulse research.
add_executable(latebrake_shared_chassis_contact_research_tests SharedChassisContactResearchTests.cpp)
target_include_directories(latebrake_shared_chassis_contact_research_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_shared_chassis_contact_research_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_shared_chassis_contact_research_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_shared_chassis_contact_research_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME SharedChassisContactResearch COMMAND latebrake_shared_chassis_contact_research_tests)

# Portable source-only four corner force yaw research.
add_executable(latebrake_four_corner_force_yaw_research_tests FourCornerForceYawResearchTests.cpp)
target_include_directories(latebrake_four_corner_force_yaw_research_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_four_corner_force_yaw_research_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_four_corner_force_yaw_research_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_four_corner_force_yaw_research_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME FourCornerForceYawResearch COMMAND latebrake_four_corner_force_yaw_research_tests)

# Portable source-only coupled contact impulse research.
add_executable(latebrake_coupled_contact_impulse_research_tests CoupledContactImpulseResearchTests.cpp)
target_include_directories(latebrake_coupled_contact_impulse_research_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_coupled_contact_impulse_research_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_coupled_contact_impulse_research_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_coupled_contact_impulse_research_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CoupledContactImpulseResearch COMMAND latebrake_coupled_contact_impulse_research_tests)

# Portable virtual track coverage and fixed-tick accounting research.
add_executable(latebrake_environment_tick_research_tests EnvironmentTickResearchTests.cpp)
target_include_directories(latebrake_environment_tick_research_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_environment_tick_research_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_environment_tick_research_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_environment_tick_research_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME EnvironmentTickResearch COMMAND latebrake_environment_tick_research_tests)

# Engine-neutral rotational clutch and signed contact-patch energy diagnostics.
add_executable(latebrake_clutch_contact_energy_tests ClutchContactEnergyResearchTests.cpp)
target_include_directories(latebrake_clutch_contact_energy_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_clutch_contact_energy_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_clutch_contact_energy_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_clutch_contact_energy_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ClutchContactEnergyResearch COMMAND latebrake_clutch_contact_energy_tests)

# Engine-neutral quarter-car midpoint integration and energy accounting.
add_executable(latebrake_quarter_car_midpoint_tests QuarterCarMidpointResearchTests.cpp)
target_include_directories(latebrake_quarter_car_midpoint_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_quarter_car_midpoint_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_quarter_car_midpoint_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_quarter_car_midpoint_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME QuarterCarMidpointResearch COMMAND latebrake_quarter_car_midpoint_tests)

# Continuous game-AI traffic conflict windows and deterministic candidate review.
add_executable(latebrake_continuous_traffic_conflict_tests ContinuousTrafficConflictResearchTests.cpp)
target_include_directories(latebrake_continuous_traffic_conflict_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_continuous_traffic_conflict_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_continuous_traffic_conflict_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_continuous_traffic_conflict_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ContinuousTrafficConflictResearch COMMAND latebrake_continuous_traffic_conflict_tests)

add_executable(latebrake_race_tests
    RaceProgressTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)

target_include_directories(latebrake_race_tests PRIVATE
    ../../Source/Latebrake/Public
)
target_compile_features(latebrake_race_tests PRIVATE cxx_std_20)

if (MSVC)
    target_compile_options(latebrake_race_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_race_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

add_test(NAME RaceProgress COMMAND latebrake_race_tests)

# New source-only bounded replay timing; does not play ghost frames in Unreal.
add_executable(latebrake_portable_replay_delta_tests PortableReplayDeltaTraceTests.cpp)
target_include_directories(latebrake_portable_replay_delta_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_portable_replay_delta_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_portable_replay_delta_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_portable_replay_delta_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME PortableReplayDeltaTrace COMMAND latebrake_portable_replay_delta_tests)


# Actual shared player/rival arcade brake thermal response, independent
# of Unreal Engine runtime and vehicle physics packaging.
add_executable(latebrake_arcade_brake_heat_tests ArcadeBrakeHeatTests.cpp)
target_include_directories(latebrake_arcade_brake_heat_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_arcade_brake_heat_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_arcade_brake_heat_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_arcade_brake_heat_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ArcadeBrakeHeat COMMAND latebrake_arcade_brake_heat_tests)

# Read-only rotor thermal inertia diagnostic, not native Chaos brake force.
add_executable(latebrake_portable_brake_thermal_tests PortableBrakeThermalInertiaTests.cpp)
target_include_directories(latebrake_portable_brake_thermal_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_portable_brake_thermal_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_portable_brake_thermal_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_portable_brake_thermal_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME PortableBrakeThermalInertia COMMAND latebrake_portable_brake_thermal_tests)


# Race-local hard wall/vehicle contacts; conservative bounded player/rival
# damage arithmetic runs in C++20 without licensed Unreal components.
add_executable(latebrake_arcade_collision_damage_tests ArcadeCollisionDamageTests.cpp)
target_include_directories(latebrake_arcade_collision_damage_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_arcade_collision_damage_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_arcade_collision_damage_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_arcade_collision_damage_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ArcadeCollisionDamage COMMAND latebrake_arcade_collision_damage_tests)

# Autonomous rival pace authority grounded in previously sampled tire
# grip and actual lateral slip, independent of Unreal build/runtime.
add_executable(latebrake_rival_grip_pace_tests RivalGripPaceTests.cpp)
target_include_directories(latebrake_rival_grip_pace_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_grip_pace_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_grip_pace_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_grip_pace_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalGripPace COMMAND latebrake_rival_grip_pace_tests)

# Test the actual composition order of route/grip/traffic/brake-hold
# policies with safe numerical fixtures; no Unreal runtime required.
add_executable(latebrake_rival_racecraft_composition_tests RivalRacecraftCompositionTests.cpp)
target_include_directories(latebrake_rival_racecraft_composition_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_racecraft_composition_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_racecraft_composition_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_racecraft_composition_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalRacecraftComposition COMMAND latebrake_rival_racecraft_composition_tests)

# Rival physical spin response: only bounded propulsion reduction based on
# real chassis yaw/lateral slip; no player or Unreal runtime dependencies.
add_executable(latebrake_rival_spin_throttle_tests RivalSpinThrottleGuardTests.cpp)
target_include_directories(latebrake_rival_spin_throttle_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_spin_throttle_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_spin_throttle_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_spin_throttle_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalSpinThrottleGuard COMMAND latebrake_rival_spin_throttle_tests)

add_executable(latebrake_pilot_tests RivalPilotTests.cpp)
target_include_directories(latebrake_pilot_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_pilot_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_pilot_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_pilot_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalPilot COMMAND latebrake_pilot_tests)

# Read-only, finite, non-commanding two-car following envelope.
add_executable(latebrake_portable_following_gap_tests PortableFollowingGapEnvelopeTests.cpp)
target_include_directories(latebrake_portable_following_gap_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_portable_following_gap_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_portable_following_gap_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_portable_following_gap_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME PortableFollowingGap COMMAND latebrake_portable_following_gap_tests)


add_executable(latebrake_rewards_tests RaceRewardsTests.cpp)
target_include_directories(latebrake_rewards_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_rewards_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rewards_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rewards_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RaceRewards COMMAND latebrake_rewards_tests)

add_executable(latebrake_route_tests RivalRouteTests.cpp)
target_include_directories(latebrake_route_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_route_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_route_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_route_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalRoute COMMAND latebrake_route_tests)

add_executable(latebrake_steering_tests SteeringFilterTests.cpp)
target_include_directories(latebrake_steering_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_steering_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_steering_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_steering_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME SteeringFilter COMMAND latebrake_steering_tests)

# v0.5.48: shared player/touch/controller/rival high-speed steering policy.
add_executable(latebrake_speed_sensitive_steering_tests
    SpeedSensitiveSteeringTests.cpp
)
target_include_directories(latebrake_speed_sensitive_steering_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_speed_sensitive_steering_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_speed_sensitive_steering_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_speed_sensitive_steering_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME SpeedSensitiveSteering COMMAND latebrake_speed_sensitive_steering_tests)

add_executable(latebrake_garage_tests GarageStateTests.cpp)
target_include_directories(latebrake_garage_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_garage_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_garage_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_garage_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME GarageState COMMAND latebrake_garage_tests)

add_executable(latebrake_hud_tests HudLayoutTests.cpp)
target_include_directories(latebrake_hud_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_hud_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_hud_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_hud_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME HudLayout COMMAND latebrake_hud_tests)

add_executable(latebrake_record_tests RecordValidationTests.cpp)
target_include_directories(latebrake_record_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_record_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_record_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_record_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RecordValidation COMMAND latebrake_record_tests)

add_executable(latebrake_input_safety_tests DriverInputSafetyTests.cpp)
target_include_directories(latebrake_input_safety_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_input_safety_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_input_safety_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_input_safety_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME DriverInputSafety COMMAND latebrake_input_safety_tests)

add_executable(latebrake_garage_tuning_tests GarageTuningKeyTests.cpp)
target_include_directories(latebrake_garage_tuning_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_garage_tuning_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_garage_tuning_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_garage_tuning_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME GarageTuningKey COMMAND latebrake_garage_tuning_tests)

add_executable(latebrake_circuit_layout_tests CircuitLayoutTests.cpp)
target_include_directories(latebrake_circuit_layout_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_circuit_layout_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_circuit_layout_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_circuit_layout_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CircuitLayout COMMAND latebrake_circuit_layout_tests)

add_executable(latebrake_track_decorations_tests TrackDecorationsTests.cpp)
target_include_directories(latebrake_track_decorations_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_track_decorations_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_track_decorations_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_track_decorations_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME TrackDecorations COMMAND latebrake_track_decorations_tests)

add_executable(latebrake_circuit_map_tests CircuitMapTests.cpp)
target_include_directories(latebrake_circuit_map_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_circuit_map_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_circuit_map_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_circuit_map_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CircuitMap COMMAND latebrake_circuit_map_tests)

# Experimental authored grip route: no engine collision/material changes.
add_executable(latebrake_portable_circuit_grip_tests PortableCircuitGripProfileTests.cpp)
target_include_directories(latebrake_portable_circuit_grip_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_portable_circuit_grip_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_portable_circuit_grip_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_portable_circuit_grip_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME PortableCircuitGripProfile COMMAND latebrake_portable_circuit_grip_tests)


add_executable(latebrake_touch_layout_tests TouchControlLayoutTests.cpp)
target_include_directories(latebrake_touch_layout_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_touch_layout_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_touch_layout_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_touch_layout_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME TouchControlLayout COMMAND latebrake_touch_layout_tests)

# Independent career rules: no Unreal SDK or licensed assets required.
foreach(name IN ITEMS GarageCatalogView GarageQuickSelect CareerCatalog CareerProgress CareerChallenges MenuNavigation ProfileWriteCheckpoint TouchDriveState TouchPressTracker TouchFingerRange TouchViewportGuard TouchViewportSafety CareerLaunchSelection CareerReplayPreparation CircuitGateCrossing DecorationBatchPlan GateDiagnostic GateDiagnosticCounters GateDiagnosticWindow CircuitStartupAudit CircuitCollisionPlan CollisionBlockSetup CircuitSpawnSafety CollisionResponsePolicy)
    add_executable(latebrake_${name}_tests ${name}Tests.cpp)
    target_include_directories(latebrake_${name}_tests PRIVATE ../../Source/Latebrake/Public)
    target_compile_features(latebrake_${name}_tests PRIVATE cxx_std_20)
    if (MSVC)
        target_compile_options(latebrake_${name}_tests PRIVATE /W4 /WX)
    else()
        target_compile_options(latebrake_${name}_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME ${name} COMMAND latebrake_${name}_tests)
endforeach()


# Bounded, engine-independent race-session tire wear and heat policy.
add_executable(latebrake_arcade_tire_tests ArcadeTireConditionTests.cpp)
target_include_directories(latebrake_arcade_tire_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_arcade_tire_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_arcade_tire_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_arcade_tire_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ArcadeTireCondition COMMAND latebrake_arcade_tire_tests)

# Observed actual XY circuit pavement; affects existing rigid-body
# motor and lateral damping only. Never a replacement for UE physics.
add_executable(latebrake_arcade_surface_traction_tests ArcadeSurfaceTractionTests.cpp)
target_include_directories(latebrake_arcade_surface_traction_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_arcade_surface_traction_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_arcade_surface_traction_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_arcade_surface_traction_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ArcadeSurfaceTraction COMMAND latebrake_arcade_surface_traction_tests)

# Strict, engine-independent rechargeable nitro/heat/physics-safety policy.
add_executable(latebrake_arcade_nitro_tests ArcadeNitroBoostTests.cpp)
target_include_directories(latebrake_arcade_nitro_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_arcade_nitro_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_arcade_nitro_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_arcade_nitro_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ArcadeNitroBoost COMMAND latebrake_arcade_nitro_tests)

# Geometrically qualified single-rival drafting boost: no Unreal SDK.
add_executable(latebrake_slipstream_tests SlipstreamDraftBoostTests.cpp)
target_include_directories(latebrake_slipstream_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_slipstream_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_slipstream_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_slipstream_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME SlipstreamDraftBoost COMMAND latebrake_slipstream_tests)

# Shared nitro/slipstream additive force budget with invalid-input gates.
add_executable(latebrake_boost_arbitration_tests ArcadeBoostArbitrationTests.cpp)
target_include_directories(latebrake_boost_arbitration_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_boost_arbitration_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_boost_arbitration_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_boost_arbitration_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ArcadeBoostArbitration COMMAND latebrake_boost_arbitration_tests)

# A finger release, invalid movement or drag off GAS must drop the
# already-smoothed motor/steering command, not only its touch ownership.
add_executable(latebrake_touch_residual_safety_tests TouchResidualSafetyTests.cpp)
target_include_directories(latebrake_touch_residual_safety_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_touch_residual_safety_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_touch_residual_safety_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_touch_residual_safety_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME TouchResidualSafety COMMAND latebrake_touch_residual_safety_tests)

# A release arriving while Unreal is paused must release the physical
# finger latch before a new pause/steering/gas press can be admitted.
add_executable(latebrake_paused_touch_release_tests PausedTouchReleaseTests.cpp)
target_include_directories(latebrake_paused_touch_release_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_paused_touch_release_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_paused_touch_release_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_paused_touch_release_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME PausedTouchRelease COMMAND latebrake_paused_touch_release_tests)

# Race sector timings need the same portable RaceProgress implementation as
# the core gate/lap tests; no Unreal headers or platform SDK are required.
add_executable(latebrake_sector_timing_tests
    SectorTimingTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_sector_timing_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_sector_timing_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_sector_timing_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_sector_timing_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME SectorTiming COMMAND latebrake_sector_timing_tests)

# RecoveryPenalty uses portable RaceProgress::AddTimePenalty, not Unreal actor
# teleportation. The engine-facing movement must be tested on real devices.
add_executable(latebrake_recovery_charge_tests
    RecoveryChargeTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_recovery_charge_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_recovery_charge_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_recovery_charge_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_recovery_charge_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RecoveryCharge COMMAND latebrake_recovery_charge_tests)

# A possessed car is not playable unless its Chaos chassis mesh,
# physical collision and all motion axes are usable. Use original
# RaceProgress.cpp to reject phantom clock accumulation across transitions.
add_executable(latebrake_race_vehicle_physics_readiness_tests
    RaceVehiclePhysicsReadinessTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_race_vehicle_physics_readiness_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_race_vehicle_physics_readiness_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_race_vehicle_physics_readiness_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_race_vehicle_physics_readiness_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RaceVehiclePhysicsReadiness COMMAND latebrake_race_vehicle_physics_readiness_tests)

# Player recovery uses the same readiness as real player scoring/clock.
# Link original RaceProgress.cpp to verify clock/counter transactions rather
# than a mocked race, without claiming an Unreal game or Android QA.
add_executable(latebrake_player_recovery_readiness_tests
    PlayerRecoveryReadinessTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_player_recovery_readiness_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_player_recovery_readiness_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_player_recovery_readiness_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_player_recovery_readiness_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME PlayerRecoveryReadiness COMMAND latebrake_player_recovery_readiness_tests)

# The career garage policy test exercises *real* race completion and restart,
# so it must link the portable RaceProgress implementation, not just headers.
add_executable(latebrake_career_garage_policy_tests
    CareerGaragePolicyTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_career_garage_policy_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_career_garage_policy_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_career_garage_policy_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_career_garage_policy_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CareerGaragePolicy COMMAND latebrake_career_garage_policy_tests)

# Rejected nonfinite actor velocity is a trace discontinuity, NOT an
# acceptable baseline for the next physics frame. Exercise all four real
# ordered gates with the original RaceProgress implementation.
add_executable(latebrake_checkpoint_velocity_continuity_tests
    CheckpointVelocityContinuityTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_checkpoint_velocity_continuity_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_checkpoint_velocity_continuity_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_checkpoint_velocity_continuity_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_checkpoint_velocity_continuity_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CheckpointVelocityContinuity COMMAND latebrake_checkpoint_velocity_continuity_tests)

# Motion-epoch gate tests use actual ordered RaceProgress, not mock Unreal
# pawns. Build with the same strict flags on all three desktop CI platforms.
add_executable(latebrake_checkpoint_motion_trace_tests
    CheckpointMotionTraceTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_checkpoint_motion_trace_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_checkpoint_motion_trace_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_checkpoint_motion_trace_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_checkpoint_motion_trace_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CheckpointMotionTrace COMMAND latebrake_checkpoint_motion_trace_tests)

# v0.5.5 player-facing finish analytics read actual RaceProgress state and
# record validation without any Unreal Engine linking or test mock.
add_executable(latebrake_finished_race_insights_tests
    FinishedRaceInsightsTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_finished_race_insights_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_finished_race_insights_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_finished_race_insights_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_finished_race_insights_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME FinishedRaceInsights COMMAND latebrake_finished_race_insights_tests)

# Bounded recent-lap ring is standalone C++20 and runs unchanged in
# the actual Unreal gameplay module. No test mocks or engine headers.
add_executable(latebrake_recent_timed_laps_tests RecentTimedLapsTests.cpp)
target_include_directories(latebrake_recent_timed_laps_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_recent_timed_laps_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_recent_timed_laps_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_recent_timed_laps_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RecentTimedLaps COMMAND latebrake_recent_timed_laps_tests)



# v0.5.9: engine-facing Tick uses this actual RaceProgress policy, not
# a clock mock. Invalid startup, pause, malformed steps, finish and
# restart are exercised with the real portable racing implementation.
add_executable(latebrake_race_clock_readiness_tests
    RaceClockReadinessTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_race_clock_readiness_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_race_clock_readiness_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_race_clock_readiness_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_race_clock_readiness_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RaceClockReadiness COMMAND latebrake_race_clock_readiness_tests)

# v0.5.10: a valid local player pawn is required before a ready track can
# accumulate real race time; linked against original game RaceProgress.
add_executable(latebrake_player_race_clock_readiness_tests
    PlayerRaceClockReadinessTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_player_race_clock_readiness_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_player_race_clock_readiness_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_player_race_clock_readiness_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_player_race_clock_readiness_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME PlayerRaceClockReadiness COMMAND latebrake_player_race_clock_readiness_tests)

# v0.5.11: checkpoint samples cannot span a pause/menu session boundary.
# Exercise all four real directional gates with actual portable race progress.
add_executable(latebrake_checkpoint_session_trace_tests
    CheckpointSessionTraceTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_checkpoint_session_trace_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_checkpoint_session_trace_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_checkpoint_session_trace_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_checkpoint_session_trace_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CheckpointSessionTrace COMMAND latebrake_checkpoint_session_trace_tests)

# v0.5.15: actual gate/race tests verify that restarting or closing a
# menu can never inherit the checkpoint's pre-transition position.
add_executable(latebrake_race_session_epoch_tests
    RaceSessionEpochTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_race_session_epoch_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_race_session_epoch_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_race_session_epoch_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_race_session_epoch_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RaceSessionEpoch COMMAND latebrake_race_session_epoch_tests)

# v0.5.17: present conservative finish estimate from real timed race laps.
add_executable(latebrake_live_race_pace_tests
    LiveRacePaceProjectionTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_live_race_pace_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_live_race_pace_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_live_race_pace_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_live_race_pace_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME LiveRacePaceProjection COMMAND latebrake_live_race_pace_tests)

# v0.5.18: rival AI must respect current player/circuit racing readiness.
add_executable(latebrake_rival_drive_readiness_tests
    RivalDriveReadinessTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_rival_drive_readiness_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_drive_readiness_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_drive_readiness_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_drive_readiness_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalDriveReadiness COMMAND latebrake_rival_drive_readiness_tests)

# Live current-lap potential is an informational best-sector floor, not a
# result, award or guaranteed ghost. Test the actual RaceProgress.cpp.
add_executable(latebrake_current_lap_potential_tests
    CurrentLapPotentialTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_current_lap_potential_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_current_lap_potential_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_current_lap_potential_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_current_lap_potential_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CurrentLapPotential COMMAND latebrake_current_lap_potential_tests)

# Live sector best feedback uses the real game race implementation and never
# claims a completed result for an unfinished split.
add_executable(latebrake_live_sector_target_tests
    LiveSectorTargetTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_live_sector_target_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_live_sector_target_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_live_sector_target_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_live_sector_target_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME LiveSectorTarget COMMAND latebrake_live_sector_target_tests)

# Real player clock, checkpoint trace and rival/recovery readiness respond
# to a latched OS deactivation even if Unreal's world pause request fails.
add_executable(latebrake_app_focus_guard_tests
    AppFocusRaceGuardTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_app_focus_guard_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_app_focus_guard_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_app_focus_guard_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_app_focus_guard_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME AppFocusRaceGuard COMMAND latebrake_app_focus_guard_tests)

# v0.5.36: committed penalties must be identical in real race clock and
# bounded audit telemetry; failed charges cannot authorize recoveries.
add_executable(latebrake_time_penalty_accounting_tests
    TimePenaltyAccountingTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_time_penalty_accounting_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_time_penalty_accounting_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_time_penalty_accounting_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_time_penalty_accounting_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME TimePenaltyAccounting COMMAND latebrake_time_penalty_accounting_tests)

# v0.5.37: distinguish the current lap's charged fees from preceding laps.
add_executable(latebrake_lap_penalty_attribution_tests
    LapPenaltyAttributionTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_lap_penalty_attribution_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_lap_penalty_attribution_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_lap_penalty_attribution_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_lap_penalty_attribution_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME LapPenaltyAttribution COMMAND latebrake_lap_penalty_attribution_tests)

# v0.5.39: a failed Unreal world pause cannot authorize new driving,
# recovery, menu navigation or duplicate-finger resume via mobile touch.
add_executable(latebrake_focus_suspended_touch_policy_tests
    FocusSuspendedTouchPolicyTests.cpp
)
target_include_directories(latebrake_focus_suspended_touch_policy_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_focus_suspended_touch_policy_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_focus_suspended_touch_policy_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_focus_suspended_touch_policy_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME FocusSuspendedTouchPolicy COMMAND latebrake_focus_suspended_touch_policy_tests)

# v0.5.40: every awarded finish needs a real clock advance for EACH lap;
# recovery charges cannot substitute for active timing evidence.
add_executable(latebrake_finish_timing_eligibility_tests
    FinishTimingEligibilityTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_finish_timing_eligibility_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_finish_timing_eligibility_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_finish_timing_eligibility_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_finish_timing_eligibility_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME FinishTimingEligibility COMMAND latebrake_finish_timing_eligibility_tests)

# v0.5.42: no motor/torque while menu, finish or OS/world pause has
# frozen the race clock, even if Unreal keeps ticking after pause failure.
add_executable(latebrake_player_drive_readiness_tests
    PlayerDriveReadinessTests.cpp
)
target_include_directories(latebrake_player_drive_readiness_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_player_drive_readiness_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_player_drive_readiness_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_player_drive_readiness_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME PlayerDriveReadiness COMMAND latebrake_player_drive_readiness_tests)

# v0.5.43: standalone manual PAUSE stays authoritative when Unreal world
# pause is rejected; prevents time, ordered gates, rivals and paid recovery.
add_executable(latebrake_manual_race_pause_guard_tests
    ManualRacePauseGuardTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_manual_race_pause_guard_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_manual_race_pause_guard_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_manual_race_pause_guard_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_manual_race_pause_guard_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ManualRacePauseGuard COMMAND latebrake_manual_race_pause_guard_tests)

# v0.5.45: actual compiled production policy .cpp plus real RaceProgress.
# Fail closed if Chaos reports nonfinite angular velocity or bad body mass.
add_executable(latebrake_vehicle_dynamics_readiness_tests
    VehicleDynamicsReadinessTests.cpp
    ../../Source/Latebrake/Private/Vehicles/VehicleDynamicsReadiness.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_vehicle_dynamics_readiness_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_vehicle_dynamics_readiness_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_vehicle_dynamics_readiness_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_vehicle_dynamics_readiness_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME VehicleDynamicsReadiness COMMAND latebrake_vehicle_dynamics_readiness_tests)

# v0.5.46+v0.5.47: paid RECOVER commits a fee only after the actual
# production verifier confirms complete pose and post-move chassis motion.
add_executable(latebrake_recovery_teleport_transaction_tests
    RecoveryTeleportTransactionTests.cpp
    ../../Source/Latebrake/Private/Racing/RecoveryTeleportVerification.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_recovery_teleport_transaction_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_recovery_teleport_transaction_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_recovery_teleport_transaction_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_recovery_teleport_transaction_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RecoveryTeleportTransaction COMMAND latebrake_recovery_teleport_transaction_tests)

# v0.5.49: link the actual production teleport verifier to rival
# request/result accounting; Unreal must still be device-qualified.
add_executable(latebrake_rival_recovery_outcome_tests
    RivalRecoveryOutcomeTests.cpp
    ../../Source/Latebrake/Private/Racing/RecoveryTeleportVerification.cpp
)
target_include_directories(latebrake_rival_recovery_outcome_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_recovery_outcome_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_recovery_outcome_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_recovery_outcome_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalRecoveryOutcome COMMAND latebrake_rival_recovery_outcome_tests)

# v0.5.50: race-clock, checkpoint, recovery and motor authorization must
# fail closed until an actual Unreal RESTART placement is verified.
add_executable(latebrake_restart_placement_guard_tests
    RestartPlacementGuardTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_restart_placement_guard_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_restart_placement_guard_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_restart_placement_guard_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_restart_placement_guard_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RestartPlacementGuard COMMAND latebrake_restart_placement_guard_tests)

# v0.5.53: production handling and advisory wrong-way UI policies.
# These strict portable tests do not execute Unreal Engine, Chaos or HUD.
add_executable(latebrake_corner_traction_assist_tests CornerTractionAssistTests.cpp)
target_include_directories(latebrake_corner_traction_assist_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_corner_traction_assist_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_corner_traction_assist_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_corner_traction_assist_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CornerTractionAssist COMMAND latebrake_corner_traction_assist_tests)

add_executable(latebrake_wrong_way_indicator_tests WrongWayIndicatorTests.cpp)
target_include_directories(latebrake_wrong_way_indicator_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_wrong_way_indicator_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_wrong_way_indicator_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_wrong_way_indicator_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME WrongWayIndicator COMMAND latebrake_wrong_way_indicator_tests)

# v0.5.60: measured driving telemetry with production implementation,
# route guidance (advisory only), and earlier opponent corner braking.
add_executable(latebrake_driving_session_stats_tests
    DrivingSessionStatsTests.cpp
    ../../Source/Latebrake/Private/Racing/DrivingSessionStats.cpp
)
target_include_directories(latebrake_driving_session_stats_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_driving_session_stats_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_driving_session_stats_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_driving_session_stats_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME DrivingSessionStats COMMAND latebrake_driving_session_stats_tests)

add_executable(latebrake_circuit_route_advisor_tests
    CircuitRouteAdvisorTests.cpp
    ../../Source/Latebrake/Private/Track/CircuitRouteAdvisor.cpp
)
target_include_directories(latebrake_circuit_route_advisor_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_circuit_route_advisor_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_circuit_route_advisor_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_circuit_route_advisor_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CircuitRouteAdvisor COMMAND latebrake_circuit_route_advisor_tests)

add_executable(latebrake_rival_corner_anticipation_tests
    RivalCornerAnticipationTests.cpp
    ../../Source/Latebrake/Private/AI/RivalCornerAnticipation.cpp
)
target_include_directories(latebrake_rival_corner_anticipation_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_corner_anticipation_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_corner_anticipation_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_corner_anticipation_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalCornerAnticipation COMMAND latebrake_rival_corner_anticipation_tests)

# v0.5.61: nearest original-circuit pavement guidance and alert debounce.
# No Unreal/Chaos runtime is exercised by this portable test.
add_executable(latebrake_off_track_advisor_tests OffTrackAdvisorTests.cpp)
target_include_directories(latebrake_off_track_advisor_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_off_track_advisor_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_off_track_advisor_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_off_track_advisor_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME OffTrackAdvisor COMMAND latebrake_off_track_advisor_tests)

# v0.5.62: production radar minimap projection, true rival marker,
# heading tick and grounded direct separation (no position ranking).
add_executable(latebrake_race_minimap_tests
    RaceMiniMapTests.cpp
    ../../Source/Latebrake/Private/Track/RaceMiniMap.cpp
)
target_include_directories(latebrake_race_minimap_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_race_minimap_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_race_minimap_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_race_minimap_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RaceMiniMap COMMAND latebrake_race_minimap_tests)

# v0.5.63: real race radar proximity alert, finite sample admission,
# 15/20-meter hysteresis, 0.6-second debounce and state invalidation.
add_executable(latebrake_rival_proximity_indicator_tests
    RivalProximityIndicatorTests.cpp
    ../../Source/Latebrake/Private/Track/RaceMiniMap.cpp
)
target_include_directories(latebrake_rival_proximity_indicator_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_proximity_indicator_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_proximity_indicator_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_proximity_indicator_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalProximityIndicator COMMAND latebrake_rival_proximity_indicator_tests)

# v0.5.65: signed direct opponent separation-rate policy on real radar
# geometry. Strict, deterministic, engine-neutral, not gameplay QA.
add_executable(latebrake_rival_relative_motion_tests
    RivalRelativeMotionTests.cpp
    ../../Source/Latebrake/Private/Track/RaceMiniMap.cpp
)
target_include_directories(latebrake_rival_relative_motion_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_relative_motion_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_relative_motion_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_relative_motion_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalRelativeMotion COMMAND latebrake_rival_relative_motion_tests)

# v0.5.66: direct production HUD geometry and hit-region safety.
add_executable(latebrake_hud_vertical_plan_tests HudVerticalPlanTests.cpp)
target_include_directories(latebrake_hud_vertical_plan_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_hud_vertical_plan_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_hud_vertical_plan_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_hud_vertical_plan_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME HudVerticalPlan COMMAND latebrake_hud_vertical_plan_tests)

# v0.5.67: phone-safe text lanes and font-driven ellipsis decisions.
add_executable(latebrake_hud_text_bounds_tests HudTextBoundsTests.cpp)
target_include_directories(latebrake_hud_text_bounds_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_hud_text_bounds_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_hud_text_bounds_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_hud_text_bounds_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME HudTextBounds COMMAND latebrake_hud_text_bounds_tests)

# v0.5.68: menu-specific vertical overflow/notice geometry.
add_executable(latebrake_hud_menu_vertical_tests HudMenuVerticalPlanTests.cpp)
target_include_directories(latebrake_hud_menu_vertical_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_hud_menu_vertical_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_hud_menu_vertical_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_hud_menu_vertical_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME HudMenuVerticalPlan COMMAND latebrake_hud_menu_vertical_tests)

# v0.5.69: bounded Results/Career/Garage menu detail pagination.
add_executable(latebrake_menu_detail_pager_tests MenuDetailPagerTests.cpp)
target_include_directories(latebrake_menu_detail_pager_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_menu_detail_pager_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_menu_detail_pager_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_menu_detail_pager_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME MenuDetailPager COMMAND latebrake_menu_detail_pager_tests)

# v0.5.70: genuine finished-run lap review using production
# RaceProgress and eight-record ring. Results presentation only.
add_executable(latebrake_recent_lap_review_tests
    RecentLapReviewTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_recent_lap_review_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_recent_lap_review_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_recent_lap_review_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_recent_lap_review_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RecentLapReview COMMAND latebrake_recent_lap_review_tests)

# v0.5.71: production-linked, engine-neutral Results insight policy.
add_executable(latebrake_recent_lap_pace_statistics_tests
    RecentLapPaceStatisticsTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_recent_lap_pace_statistics_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_recent_lap_pace_statistics_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_recent_lap_pace_statistics_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_recent_lap_pace_statistics_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RecentLapPaceStatistics COMMAND latebrake_recent_lap_pace_statistics_tests)

# v0.5.71: production-linked, engine-neutral Results insight policy.
add_executable(latebrake_best_sector_review_tests
    BestSectorReviewTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_best_sector_review_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_best_sector_review_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_best_sector_review_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_best_sector_review_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME BestSectorReview COMMAND latebrake_best_sector_review_tests)

# v0.5.71: production-linked, engine-neutral Results insight policy.
add_executable(latebrake_sampled_driving_review_tests
    SampledDrivingReviewTests.cpp
    ../../Source/Latebrake/Private/Racing/DrivingSessionStats.cpp
)
target_include_directories(latebrake_sampled_driving_review_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_sampled_driving_review_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_sampled_driving_review_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_sampled_driving_review_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME SampledDrivingReview COMMAND latebrake_sampled_driving_review_tests)

# v0.5.72: production camera framing policy remains Unreal-free and strict.
add_executable(latebrake_camera_presets_tests CameraPresetsTests.cpp)
target_include_directories(latebrake_camera_presets_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_camera_presets_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_camera_presets_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_camera_presets_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CameraPresets COMMAND latebrake_camera_presets_tests)

# v0.5.72: real disjoint touch geometry and one-shot CAM admission.
add_executable(latebrake_touch_camera_cycle_policy_tests TouchCameraCyclePolicyTests.cpp)
target_include_directories(latebrake_touch_camera_cycle_policy_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_touch_camera_cycle_policy_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_touch_camera_cycle_policy_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_touch_camera_cycle_policy_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME TouchCameraCyclePolicy COMMAND latebrake_touch_camera_cycle_policy_tests)

# v0.5.73: source-observed arcade drift meter, never an award/record.
add_executable(latebrake_drift_combo_meter_tests DriftComboMeterTests.cpp)
target_include_directories(latebrake_drift_combo_meter_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_drift_combo_meter_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_drift_combo_meter_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_drift_combo_meter_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME DriftComboMeter COMMAND latebrake_drift_combo_meter_tests)

# v0.5.74: player-axis noise gates are independent of Unreal and rivals.
add_executable(latebrake_drive_axis_deadzone_tests DriveAxisDeadzoneTests.cpp)
target_include_directories(latebrake_drive_axis_deadzone_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_drive_axis_deadzone_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_drive_axis_deadzone_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_drive_axis_deadzone_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME DriveAxisDeadzone COMMAND latebrake_drive_axis_deadzone_tests)

# v0.5.75: exact frame-boundary race clock/start-gate source contract.
add_executable(latebrake_race_start_lights_tests
    RaceStartLightsTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_race_start_lights_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_race_start_lights_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_race_start_lights_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_race_start_lights_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RaceStartLights COMMAND latebrake_race_start_lights_tests)

# Next source candidate: honest per-run forward launch speed estimate.
add_executable(latebrake_launch_speed_meter_tests
    LaunchSpeedMeterTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp
)
target_include_directories(latebrake_launch_speed_meter_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_launch_speed_meter_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_launch_speed_meter_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_launch_speed_meter_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME LaunchSpeedMeter COMMAND latebrake_launch_speed_meter_tests)

# Optional actual world-velocity G-force telemetry; no Unreal dependency.
add_executable(latebrake_vehicle_g_force_meter_tests
    VehicleGForceMeterTests.cpp
)
target_include_directories(latebrake_vehicle_g_force_meter_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_vehicle_g_force_meter_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_vehicle_g_force_meter_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_vehicle_g_force_meter_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME VehicleGForceMeter COMMAND latebrake_vehicle_g_force_meter_tests)

# Decorative, non-physical wheel rotation/steering from genuine car velocity.
add_executable(latebrake_wheel_visual_motion_tests WheelVisualMotionTests.cpp)
target_include_directories(latebrake_wheel_visual_motion_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_wheel_visual_motion_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_wheel_visual_motion_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_wheel_visual_motion_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME WheelVisualMotion COMMAND latebrake_wheel_visual_motion_tests)

# Physical player-aware AI caution: no Unreal SDK, no race placement changes.
add_executable(latebrake_rival_traffic_awareness_tests RivalTrafficAwarenessTests.cpp)
target_include_directories(latebrake_rival_traffic_awareness_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_traffic_awareness_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_traffic_awareness_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_traffic_awareness_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalTrafficAwareness COMMAND latebrake_rival_traffic_awareness_tests)

# A short post-emergency brake hold for the single offline prototype rival.
# No Unreal, network, physics force or results dependencies.
add_executable(latebrake_rival_following_brake_hold_tests
    RivalFollowingBrakeHoldTests.cpp)
target_include_directories(latebrake_rival_following_brake_hold_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_following_brake_hold_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_following_brake_hold_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_following_brake_hold_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalFollowingBrakeHold COMMAND latebrake_rival_following_brake_hold_tests)

# Optional brake/reverse visual signals, not vehicle braking physics.
add_executable(latebrake_vehicle_signal_lights_tests VehicleSignalLightsTests.cpp)
target_include_directories(latebrake_vehicle_signal_lights_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_vehicle_signal_lights_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_vehicle_signal_lights_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_vehicle_signal_lights_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME VehicleSignalLights COMMAND latebrake_vehicle_signal_lights_tests)

# Observed best-lap ghost poses: bounded source-only run-local visual trace.
add_executable(latebrake_best_lap_ghost_tests BestLapGhostTests.cpp)
target_include_directories(latebrake_best_lap_ghost_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_best_lap_ghost_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_best_lap_ghost_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_best_lap_ghost_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME BestLapGhost COMMAND latebrake_best_lap_ghost_tests)

# Player-only display preference. Ghost recording, official race timing and
# saved progression remain unchanged when a visual replay is hidden.
add_executable(latebrake_ghost_display_preference_tests GhostDisplayPreferenceTests.cpp)
target_include_directories(latebrake_ghost_display_preference_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_ghost_display_preference_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_ghost_display_preference_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_ghost_display_preference_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME GhostDisplayPreference COMMAND latebrake_ghost_display_preference_tests)

# Android-only ghost visibility action: exact shared touch rectangle and
# authoritative eligibility. No engine headers or game packages required.
add_executable(latebrake_ghost_touch_policy_tests GhostTouchPolicyTests.cpp)
target_include_directories(latebrake_ghost_touch_policy_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_ghost_touch_policy_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_ghost_touch_policy_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_ghost_touch_policy_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME GhostTouchPolicy COMMAND latebrake_ghost_touch_policy_tests)

# Read-only separation between real car and same-lap-time ghost position.
# No signed race position, physics forces, timing or awards involved.
add_executable(latebrake_ghost_separation_tests GhostSeparationTests.cpp)
target_include_directories(latebrake_ghost_separation_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_ghost_separation_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_ghost_separation_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_ghost_separation_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME GhostSeparation COMMAND latebrake_ghost_separation_tests)

# Read-only rigid-body travel direction relative to the car heading.
add_executable(latebrake_chassis_slip_angle_meter_tests
    ChassisSlipAngleMeterTests.cpp)
target_include_directories(latebrake_chassis_slip_angle_meter_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_chassis_slip_angle_meter_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_chassis_slip_angle_meter_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_chassis_slip_angle_meter_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ChassisSlipAngleMeter COMMAND latebrake_chassis_slip_angle_meter_tests)

# Source-only chassis lag-spike resistance shared by player and rival pawn.
add_executable(latebrake_frame_stable_damping_tests FrameStableDampingTests.cpp)
target_include_directories(latebrake_frame_stable_damping_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_frame_stable_damping_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_frame_stable_damping_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_frame_stable_damping_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME FrameStableDamping COMMAND latebrake_frame_stable_damping_tests)

# Held, temporary human rear-view; the base chase preset remains unchanged.
add_executable(latebrake_held_look_back_camera_tests HeldLookBackCameraTests.cpp)
target_include_directories(latebrake_held_look_back_camera_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_held_look_back_camera_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_held_look_back_camera_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_held_look_back_camera_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME HeldLookBackCamera COMMAND latebrake_held_look_back_camera_tests)

# Real forward chassis speed affects human camera optics only, never handling.
add_executable(latebrake_speed_reactive_fov_tests SpeedReactiveCameraFovTests.cpp)
target_include_directories(latebrake_speed_reactive_fov_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_speed_reactive_fov_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_speed_reactive_fov_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_speed_reactive_fov_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME SpeedReactiveCameraFov COMMAND latebrake_speed_reactive_fov_tests)

# Source-only camera look-ahead: human chase yaw is a bounded visual
# response to measured signed forward speed and filtered steering.
# This does not qualify UE camera animation or cooked gameplay.
add_executable(latebrake_corner_look_ahead_camera_tests
    CornerLookAheadCameraTests.cpp)
target_include_directories(latebrake_corner_look_ahead_camera_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_corner_look_ahead_camera_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_corner_look_ahead_camera_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_corner_look_ahead_camera_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CornerLookAheadCamera COMMAND
    latebrake_corner_look_ahead_camera_tests)

# Source-only human handbrake policy; no claims about tire/suspension simulation.
add_executable(latebrake_handbrake_drive_tests HandbrakeDrivePolicyTests.cpp)
target_include_directories(latebrake_handbrake_drive_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_handbrake_drive_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_handbrake_drive_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_handbrake_drive_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME HandbrakeDrivePolicy COMMAND latebrake_handbrake_drive_tests)

# Current-rate projected stop distance is observational only (no UE runtime).
add_executable(latebrake_observed_brake_distance_tests ObservedBrakeDistanceTests.cpp)
target_include_directories(latebrake_observed_brake_distance_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_observed_brake_distance_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_observed_brake_distance_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_observed_brake_distance_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ObservedBrakeDistance COMMAND latebrake_observed_brake_distance_tests)

# Combined production arcade force policies: on-road/off-road,
# impact, tires, thermal braking, corner assist, nitro and drafting.
# Real UHT/Chaos and installed game QA are separate mandatory gates.
add_executable(latebrake_arcade_drive_composition_tests
    ArcadeDriveCompositionTests.cpp)
target_include_directories(latebrake_arcade_drive_composition_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_arcade_drive_composition_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_arcade_drive_composition_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_arcade_drive_composition_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ArcadeDriveComposition COMMAND latebrake_arcade_drive_composition_tests)

# Prototype reverse gear: constrain only signed backwards chassis motion,
# preserve lateral slides and forward/nitro speed, no Unreal build required.
add_executable(latebrake_arcade_reverse_speed_tests ArcadeReverseSpeedLimitTests.cpp)
target_include_directories(latebrake_arcade_reverse_speed_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_arcade_reverse_speed_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_arcade_reverse_speed_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_arcade_reverse_speed_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ArcadeReverseSpeedLimit COMMAND latebrake_arcade_reverse_speed_tests)

# Actual rigid-body motor power tapers near gear-specific measured speed caps.
# Shared by normal propulsion, nitro and drafting; no Unreal game runtime.
add_executable(latebrake_gear_aware_motor_power_tests GearAwareMotorPowerTests.cpp)
target_include_directories(latebrake_gear_aware_motor_power_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_gear_aware_motor_power_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_gear_aware_motor_power_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_gear_aware_motor_power_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME GearAwareMotorPower COMMAND latebrake_gear_aware_motor_power_tests)

# Rival reacts to measured, confirmed dirt and previous accepted chassis
# damage without steering changes, free acceleration or race authority.
add_executable(latebrake_rival_surface_damage_pace_tests
    RivalSurfaceDamagePaceTests.cpp)
target_include_directories(latebrake_rival_surface_damage_pace_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_surface_damage_pace_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_surface_damage_pace_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_surface_damage_pace_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalSurfaceDamagePace COMMAND
    latebrake_rival_surface_damage_pace_tests)

# Recover a fast-sliding or circling physical rival that makes no meaningful
# progress toward its actual next waypoint, without changing lap authority.
add_executable(latebrake_rival_no_approach_recovery_tests
    RivalNoApproachRecoveryTests.cpp)
target_include_directories(latebrake_rival_no_approach_recovery_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_no_approach_recovery_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_no_approach_recovery_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_no_approach_recovery_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalNoApproachRecovery COMMAND
    latebrake_rival_no_approach_recovery_tests)

# Measured Chaos yaw rate damps same-direction waypoint steering without
# touching rival throttle, braking, route progress or player handling.
add_executable(latebrake_rival_yaw_rate_steering_tests
    RivalYawRateSteeringTests.cpp)
target_include_directories(latebrake_rival_yaw_rate_steering_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_yaw_rate_steering_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_yaw_rate_steering_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_yaw_rate_steering_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalYawRateSteering COMMAND
    latebrake_rival_yaw_rate_steering_tests)

# Real rival waypoint advancement shares the player's 3D directional
# checkpoint geometry rather than awarding a proximity-only sphere visit.
add_executable(latebrake_rival_directional_gate_tests
    RivalDirectionalGateTests.cpp)
target_include_directories(latebrake_rival_directional_gate_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_directional_gate_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_directional_gate_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_directional_gate_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalDirectionalGate COMMAND
    latebrake_rival_directional_gate_tests)

# The rival may only finish a checkpoint after a forward plane crossing,
# never when its generic waypoint planner reaches a radial stop distance.
add_executable(latebrake_rival_gate_run_through_tests
    RivalGateRunThroughTests.cpp
    ../../Source/Latebrake/Private/AI/RivalBendLineStrategy.cpp)
target_include_directories(latebrake_rival_gate_run_through_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_gate_run_through_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_gate_run_through_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_gate_run_through_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalGateRunThrough COMMAND
    latebrake_rival_gate_run_through_tests)

# Arcade-only local human traction assist when real Chaos yaw and lateral
# velocity jointly identify a high-speed spin; no Unreal/device build here.
add_executable(latebrake_human_spin_traction_tests
    HumanSpinTractionControlTests.cpp)
target_include_directories(latebrake_human_spin_traction_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_human_spin_traction_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_human_spin_traction_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_human_spin_traction_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME HumanSpinTractionControl COMMAND
    latebrake_human_spin_traction_tests)

# Read-only physical spin-assist display model: never changes engine force,
# result timing or player economy; tested with 200k deterministic frames.
add_executable(latebrake_human_spin_assist_meter_tests
    HumanSpinAssistMeterTests.cpp)
target_include_directories(latebrake_human_spin_assist_meter_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_human_spin_assist_meter_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_human_spin_assist_meter_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_human_spin_assist_meter_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME HumanSpinAssistMeter COMMAND latebrake_human_spin_assist_meter_tests)

# Advisory only: compare player and rival accepted directional checkpoint
# totals, never direct distance/ranking/finish timing or career rewards.
add_executable(latebrake_rival_gate_gap_tests RivalGateGapTests.cpp)
target_include_directories(latebrake_rival_gate_gap_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_gate_gap_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_gate_gap_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_gate_gap_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalGateGap COMMAND latebrake_rival_gate_gap_tests)

# Same accepted gate ordinal + measured same-straight coordinates: provisional
# human-versus-rival progress advisory, never official race classification.
add_executable(latebrake_rival_same_segment_tests RivalSameSegmentOrderTests.cpp)
target_include_directories(latebrake_rival_same_segment_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_same_segment_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_same_segment_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_same_segment_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalSameSegmentOrder COMMAND latebrake_rival_same_segment_tests)

# Shared player/rival engine thermal state: strict portable C++20 QA.
add_executable(latebrake_arcade_engine_heat_tests ArcadeEngineHeatTests.cpp)
target_include_directories(latebrake_arcade_engine_heat_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_arcade_engine_heat_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_arcade_engine_heat_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_arcade_engine_heat_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ArcadeEngineHeat COMMAND latebrake_arcade_engine_heat_tests)

# Real rival AI reads the prior qualified engine heat meter and may only
# ease its throttle, not override route/traffic brakes or steering.
add_executable(latebrake_rival_engine_heat_pace_tests
    RivalEngineHeatPaceTests.cpp)
target_include_directories(latebrake_rival_engine_heat_pace_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_engine_heat_pace_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_engine_heat_pace_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_engine_heat_pace_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalEngineHeatPace COMMAND
    latebrake_rival_engine_heat_pace_tests)

# Desktop visual race instruments: pure viewport and meter policy.
# This test does not claim rendered Unreal/Android QA.
add_executable(latebrake_hud_instrument_tests HudInstrumentClusterTests.cpp)
target_include_directories(latebrake_hud_instrument_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_hud_instrument_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_hud_instrument_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_hud_instrument_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME HudInstrumentCluster COMMAND latebrake_hud_instrument_tests)

# Decorative garage body variants are pure source policy (not Unreal art QA).
add_executable(latebrake_vehicle_visual_recipe_tests VehicleVisualRecipeTests.cpp)
target_include_directories(latebrake_vehicle_visual_recipe_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_vehicle_visual_recipe_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_vehicle_visual_recipe_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_vehicle_visual_recipe_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME VehicleVisualRecipe COMMAND latebrake_vehicle_visual_recipe_tests)

# Desktop-only Canvas menu buttons share one pure geometry/hit-test policy.
add_executable(latebrake_menu_mouse_tests HudMenuMouseControlsTests.cpp)
target_include_directories(latebrake_menu_mouse_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_menu_mouse_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_menu_mouse_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_menu_mouse_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME HudMenuMouseControls COMMAND latebrake_menu_mouse_tests)

# Transient two-step garage purchase gate: no Unreal SDK or SaveGame needed.
add_executable(latebrake_garage_purchase_confirm_tests GaragePurchaseConfirmationTests.cpp)
target_include_directories(latebrake_garage_purchase_confirm_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_garage_purchase_confirm_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_garage_purchase_confirm_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_garage_purchase_confirm_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME GaragePurchaseConfirmation COMMAND latebrake_garage_purchase_confirm_tests)
 
# Gameplay UX: a bounded, read-only, human forward-throttle stall hint.
# No engine SDK, teleport, score or stored career data is touched by this test.
add_executable(latebrake_stuck_recovery_hint_tests StuckRecoveryHintTests.cpp)
target_include_directories(latebrake_stuck_recovery_hint_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_stuck_recovery_hint_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_stuck_recovery_hint_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_stuck_recovery_hint_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME StuckRecoveryHint COMMAND latebrake_stuck_recovery_hint_tests)

# Offline lap-time-only pit forecast; no Unreal tire/pit/reward authority.
add_executable(latebrake_portable_pit_window_tests PortablePitWindowForecastTests.cpp)
target_include_directories(latebrake_portable_pit_window_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_portable_pit_window_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_portable_pit_window_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_portable_pit_window_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME PortablePitWindowForecast COMMAND latebrake_portable_pit_window_tests)


# Production Unreal game pit service: engine-free geometry, timing and
# single-stop latch semantics. This does not prove editor or packaged QA.
add_executable(latebrake_race_pit_service_tests RacePitServiceTests.cpp)
target_include_directories(latebrake_race_pit_service_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_race_pit_service_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_race_pit_service_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_race_pit_service_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RacePitService COMMAND latebrake_race_pit_service_tests)

# Cross-system stationary service uses the ACTUAL existing arcade damage,
# tire-wear and nitro implementations without faking an Unreal runtime.
add_executable(latebrake_race_pit_vehicle_tests RacePitVehicleServiceTests.cpp)
target_include_directories(latebrake_race_pit_vehicle_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_race_pit_vehicle_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_race_pit_vehicle_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_race_pit_vehicle_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RacePitVehicleService COMMAND latebrake_race_pit_vehicle_tests)

# Six original, fixed-identity cosmetic body-kit shapes; no Unreal SDK,
# Chaos contact, purchased assets, or gameplay progression in this policy.
add_executable(latebrake_vehicle_body_kit_tests VehicleBodyKitRecipeTests.cpp)
target_include_directories(latebrake_vehicle_body_kit_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_vehicle_body_kit_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_vehicle_body_kit_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_vehicle_body_kit_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME VehicleBodyKit COMMAND latebrake_vehicle_body_kit_tests)

# Read-only Unreal race radar pit symbol: the geometry comes from the same
# shared circuit point used by the actual player chassis service policy.
add_executable(latebrake_race_pit_radar_tests RacePitRadarTests.cpp)
target_include_directories(latebrake_race_pit_radar_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_race_pit_radar_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_race_pit_radar_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_race_pit_radar_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RacePitRadar COMMAND latebrake_race_pit_radar_tests)

# A held Android PIT action has its own original finger owner, separate
# from steering, throttle and all press-only menu controls.
add_executable(latebrake_touch_pit_hold_tests TouchPitHoldTests.cpp)
target_include_directories(latebrake_touch_pit_hold_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_touch_pit_hold_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_touch_pit_hold_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_touch_pit_hold_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME TouchPitHold COMMAND latebrake_touch_pit_hold_tests)

# Six original body/accent/canopy color schemes are deterministic,
# engine-neutral data. No new materials or binaries enter Git history.
add_executable(latebrake_vehicle_paint_recipe_tests VehiclePaintRecipeTests.cpp)
target_include_directories(latebrake_vehicle_paint_recipe_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_vehicle_paint_recipe_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_vehicle_paint_recipe_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_vehicle_paint_recipe_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME VehiclePaintRecipe COMMAND latebrake_vehicle_paint_recipe_tests)

# The optional Unreal PIT bay outline must stay strictly inside the
# physical service radius, on pavement and outside checkpoint authority.
add_executable(latebrake_pit_bay_paint_tests PitBayPaintTests.cpp)
target_include_directories(latebrake_pit_bay_paint_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_pit_bay_paint_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_pit_bay_paint_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_pit_bay_paint_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME PitBayPaint COMMAND latebrake_pit_bay_paint_tests)

# Real physical pit status diagnostics are observational; they cannot award
# a repair or mutate the racing chassis. Run on Win/Linux/macOS portable CI.
add_executable(latebrake_race_pit_guidance_tests RacePitGuidanceTests.cpp)
target_include_directories(latebrake_race_pit_guidance_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_race_pit_guidance_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_race_pit_guidance_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_race_pit_guidance_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RacePitGuidance COMMAND latebrake_race_pit_guidance_tests)

# Source-defined career awards must accept all six compatible garage
# IDs, reject corrupt IDs and preserve one-time credits and save schema.
add_executable(latebrake_career_six_car_eligibility_tests
    CareerSixCarEligibilityTests.cpp)
target_include_directories(latebrake_career_six_car_eligibility_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_career_six_car_eligibility_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_career_six_car_eligibility_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_career_six_car_eligibility_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CareerSixCarEligibility
    COMMAND latebrake_career_six_car_eligibility_tests)

# HUD-only discrete gate progress: real race counters, not position or rewards.
add_executable(latebrake_race_gate_progress_gauge_tests RaceGateProgressGaugeTests.cpp)
target_include_directories(latebrake_race_gate_progress_gauge_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_race_gate_progress_gauge_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_race_gate_progress_gauge_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_race_gate_progress_gauge_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RaceGateProgressGauge COMMAND latebrake_race_gate_progress_gauge_tests)

# Real Garage Canvas comparison & upgrade price previews: cosmetic/read-only.
add_executable(latebrake_garage_comparison_tests GarageComparisonViewTests.cpp)
target_include_directories(latebrake_garage_comparison_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_garage_comparison_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_garage_comparison_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_garage_comparison_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME GarageComparisonView COMMAND latebrake_garage_comparison_tests)

# Retrospective same-gate split timing from independently accepted rival/player gates.
add_executable(latebrake_rival_matched_gate_splits_tests RivalMatchedGateSplitsTests.cpp)
target_include_directories(latebrake_rival_matched_gate_splits_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_matched_gate_splits_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_matched_gate_splits_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_matched_gate_splits_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalMatchedGateSplits COMMAND latebrake_rival_matched_gate_splits_tests)

# Actual Quick Race menu event selection on existing keyboard/controller/touch browse.
add_executable(latebrake_quick_race_mode_picker_tests QuickRaceModePickerTests.cpp)
target_include_directories(latebrake_quick_race_mode_picker_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_quick_race_mode_picker_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_quick_race_mode_picker_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_quick_race_mode_picker_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME QuickRaceModePicker COMMAND latebrake_quick_race_mode_picker_tests)

# Session-local quick-race rival pace: never weakens safety or career reward gates.
add_executable(latebrake_rival_difficulty_preset_tests RivalDifficultyPresetTests.cpp)
target_include_directories(latebrake_rival_difficulty_preset_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_difficulty_preset_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_difficulty_preset_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_difficulty_preset_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalDifficultyPreset COMMAND latebrake_rival_difficulty_preset_tests)

# Read-only solo Time Attack PB clock budget from valid persisted race records.
add_executable(latebrake_time_attack_pb_target_tests
    TimeAttackPersonalBestTargetTests.cpp)
target_include_directories(latebrake_time_attack_pb_target_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_time_attack_pb_target_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_time_attack_pb_target_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_time_attack_pb_target_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME TimeAttackPersonalBestTarget
    COMMAND latebrake_time_attack_pb_target_tests)

# Real UE actor cosmetic next-gate objective; scoring and checkpoint tracing unchanged.
add_executable(latebrake_gate_objective_visual_tests GateObjectiveVisualTests.cpp)
target_include_directories(latebrake_gate_objective_visual_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_gate_objective_visual_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_gate_objective_visual_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_gate_objective_visual_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME GateObjectiveVisual COMMAND latebrake_gate_objective_visual_tests)

# Quick Race Results compares a saved post-finish PB with the pre-run snapshot.
add_executable(latebrake_quick_race_record_review_tests QuickRaceRecordReviewTests.cpp)
target_include_directories(latebrake_quick_race_record_review_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_quick_race_record_review_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_quick_race_record_review_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_quick_race_record_review_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME QuickRaceRecordReview COMMAND latebrake_quick_race_record_review_tests)

# Cosmetic Unreal 3D grid gantry observes the existing race start authority.
add_executable(latebrake_start_gantry_visual_tests StartGantryVisualTests.cpp)
target_include_directories(latebrake_start_gantry_visual_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_start_gantry_visual_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_start_gantry_visual_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_start_gantry_visual_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME StartGantryVisual COMMAND latebrake_start_gantry_visual_tests)

# Read-only result of independent rival final gate progress (not official rank).
add_executable(latebrake_rival_finish_observation_tests RivalFinishObservationTests.cpp)
target_include_directories(latebrake_rival_finish_observation_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_finish_observation_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_finish_observation_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_finish_observation_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalFinishObservation COMMAND latebrake_rival_finish_observation_tests)

# Cosmetic 3/2/1 braking reference bars on the original Unreal circuit.
add_executable(latebrake_braking_reference_boards_tests BrakingReferenceBoardsTests.cpp)
target_include_directories(latebrake_braking_reference_boards_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_braking_reference_boards_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_braking_reference_boards_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_braking_reference_boards_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME BrakingReferenceBoards COMMAND latebrake_braking_reference_boards_tests)

# Standalone Win32 prototype event selection: solo challenges must have no
# AI rivals, while the two competitive races still configure three.
add_executable(latebrake_preview_race_modes_tests PreviewRaceModesTests.cpp)
target_include_directories(latebrake_preview_race_modes_tests PRIVATE
    ../../Experiments/Win32Preview)
target_compile_features(latebrake_preview_race_modes_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_preview_race_modes_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_preview_race_modes_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME PreviewRaceModes COMMAND latebrake_preview_race_modes_tests)

# Optional forward-pointing painted arrows on all four original corners;
# pure geometry policies independent of actual Unreal editor/rendering.
add_executable(latebrake_corner_chevron_tests CornerApproachChevronsTests.cpp)
target_include_directories(latebrake_corner_chevron_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_corner_chevron_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_corner_chevron_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_corner_chevron_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME CornerApproachChevrons COMMAND latebrake_corner_chevron_tests)

# Run-local observed rival finishing clock, not official race placement or
# hardware-verified timing. No Unreal dependency is needed for this policy.
add_executable(latebrake_rival_finish_clock_review_tests RivalFinishClockReviewTests.cpp)
target_include_directories(latebrake_rival_finish_clock_review_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_finish_clock_review_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_finish_clock_review_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_finish_clock_review_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalFinishClockReview COMMAND latebrake_rival_finish_clock_review_tests)

# Real player/rival chassis road-load policy. Pure C++20 input and forces:
# verified arithmetic is not a packaged Unreal physics benchmark.
add_executable(latebrake_progressive_road_load_tests ProgressiveRoadLoadTests.cpp)
target_include_directories(latebrake_progressive_road_load_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_progressive_road_load_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_progressive_road_load_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_progressive_road_load_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ProgressiveRoadLoad COMMAND latebrake_progressive_road_load_tests)

# A bounded speed/rotation-aware yaw controller used by the actual shared
# player/rival Unreal chassis, verified independently of licensed UE runtime.
add_executable(latebrake_speed_aware_yaw_tests SpeedAwareYawTorqueTests.cpp)
target_include_directories(latebrake_speed_aware_yaw_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_speed_aware_yaw_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_speed_aware_yaw_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_speed_aware_yaw_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME SpeedAwareYawTorque COMMAND latebrake_speed_aware_yaw_tests)

# Four forward gears, reverse safety and an actual per-car shift impulse
# applied to existing shared Unreal motor force; no licensed UE dependency.
add_executable(latebrake_automatic_transmission_tests AutomaticTransmissionTests.cpp)
target_include_directories(latebrake_automatic_transmission_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_automatic_transmission_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_automatic_transmission_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_automatic_transmission_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME AutomaticTransmission COMMAND latebrake_automatic_transmission_tests)

# Measured longitudinal rigid-body service and handbrake forces; preserves
# existing Chaos brake heat / tire / off-pavement state without a false ABS.
add_executable(latebrake_grip_limited_braking_tests GripLimitedBrakingTests.cpp)
target_include_directories(latebrake_grip_limited_braking_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_grip_limited_braking_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_grip_limited_braking_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_grip_limited_braking_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME GripLimitedBraking COMMAND latebrake_grip_limited_braking_tests)

# Real shared player/rival Chaos body-right lateral force, bounded by
# observed grip and SAME-FRAME service/handbrake deceleration allowance.
add_executable(latebrake_lateral_grip_budget_tests LateralGripBudgetTests.cpp)
target_include_directories(latebrake_lateral_grip_budget_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_lateral_grip_budget_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_lateral_grip_budget_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_lateral_grip_budget_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME LateralGripBudget COMMAND latebrake_lateral_grip_budget_tests)

# Real single-rival inbound turn brake distances share actual service-
# brake, surface/tire/damage and heat policy. Not an Unreal runtime test.
add_executable(latebrake_rival_corner_brake_envelope_tests RivalCornerBrakeEnvelopeTests.cpp)
target_include_directories(latebrake_rival_corner_brake_envelope_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_corner_brake_envelope_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_corner_brake_envelope_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_corner_brake_envelope_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalCornerBrakeEnvelope COMMAND latebrake_rival_corner_brake_envelope_tests)

# Actual existing one-rival same-straight human overtaking lane policy.
# Physically observed world XY geometry only; Unreal drive still gated.
add_executable(latebrake_rival_straight_pass_assist_tests RivalStraightPassAssistTests.cpp)
target_include_directories(latebrake_rival_straight_pass_assist_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_straight_pass_assist_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_straight_pass_assist_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_straight_pass_assist_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalStraightPassAssist COMMAND latebrake_rival_straight_pass_assist_tests)

# Real Unreal rival pass/traffic arbitration: restoring original route
# steering under observed collision braking, portable arithmetic only.
add_executable(latebrake_rival_pass_traffic_resolution_tests RivalPassTrafficResolutionTests.cpp)
target_include_directories(latebrake_rival_pass_traffic_resolution_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_rival_pass_traffic_resolution_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_rival_pass_traffic_resolution_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_rival_pass_traffic_resolution_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME RivalPassTrafficResolution COMMAND latebrake_rival_pass_traffic_resolution_tests)

# The actual rigid-body motor/grip/yaw contact multiplier is fed by real
# WorldStatic traces in the UE pawn. Pure numerical policy stays portable.
add_executable(latebrake_chassis_ground_contact_traction_tests ChassisGroundContactTractionTests.cpp)
target_include_directories(latebrake_chassis_ground_contact_traction_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_chassis_ground_contact_traction_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_chassis_ground_contact_traction_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_chassis_ground_contact_traction_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ChassisGroundContactTraction COMMAND latebrake_chassis_ground_contact_traction_tests)

# Show accepted real-Chaos-ground contact states only; no UE headers or
# authority over the real physical chassis, race clock or score.
add_executable(latebrake_chassis_contact_readout_tests ChassisContactReadoutTests.cpp)
target_include_directories(latebrake_chassis_contact_readout_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_chassis_contact_readout_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_chassis_contact_readout_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_chassis_contact_readout_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ChassisContactReadout COMMAND latebrake_chassis_contact_readout_tests)

# Android race-action safety: the first touch delivered after viewport
# rotation/inset changes may not dispatch PAUSE/RECOVER/RESTART or re-arm
# a held action finger. The 100k transition test is pure C++20, not
# a substitute for actual Android touch lifecycle/device qualification.
add_executable(latebrake_touch_viewport_action_epoch_tests TouchViewportActionEpochTests.cpp)
target_include_directories(latebrake_touch_viewport_action_epoch_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_touch_viewport_action_epoch_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_touch_viewport_action_epoch_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_touch_viewport_action_epoch_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME TouchViewportActionEpoch COMMAND latebrake_touch_viewport_action_epoch_tests)


# Existing six-car Unreal pawn: physically near-bumper point-light alignment.
# Portable C++ geometry test; never substitute it for UE rendered QA.
add_executable(latebrake_vehicle_rear_lamp_layout_tests VehicleRearLampLayoutTests.cpp)
target_include_directories(latebrake_vehicle_rear_lamp_layout_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_vehicle_rear_lamp_layout_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_vehicle_rear_lamp_layout_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_vehicle_rear_lamp_layout_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME VehicleRearLampLayout COMMAND latebrake_vehicle_rear_lamp_layout_tests)

# Human-only cosmetic chase-to-chase framing transition. No UE/Chaos
# dependency and no movement, checkpoint or save authority.
add_executable(latebrake_chase_camera_transition_tests
    ChaseCameraTransitionTests.cpp)
target_include_directories(latebrake_chase_camera_transition_tests PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_chase_camera_transition_tests PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_chase_camera_transition_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_chase_camera_transition_tests PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME ChaseCameraTransition
    COMMAND latebrake_chase_camera_transition_tests)

# Experimental research-only C++20 libraries ported from the earlier
# source-review branch. No Unreal/Chaos adapters or playable game code are
# enabled here. Each original domain fixture builds with all warnings errors.
function(add_latebrake_portable_research_test suffix)
    set(target "latebrake_research_${suffix}")
    add_executable(${target} "${suffix}Tests.cpp")
    target_include_directories(${target} PRIVATE ../../Source/Latebrake/Public)
    target_compile_features(${target} PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME "Research${suffix}" COMMAND ${target})
endfunction()

add_latebrake_portable_research_test(AerodynamicWakeTraffic)
add_latebrake_portable_research_test(BrakePressureCoherence)
add_latebrake_portable_research_test(CornerGripForecast)
add_latebrake_portable_research_test(DrivingInputsAndTraffic)
add_latebrake_portable_research_test(PhysicalRaceOperationsEvidence)
add_latebrake_portable_research_test(PhysicalRideAndContact)
add_latebrake_portable_research_test(PhysicalSafetyControlFusion)
add_latebrake_portable_research_test(PhysicalSurfaceGripAtlas)
add_latebrake_portable_research_test(RaceEngineerTelemetry)
add_latebrake_portable_research_test(RacecraftExtendedSystems)
add_latebrake_portable_research_test(RacecraftFoundations)
add_latebrake_portable_research_test(TelemetryAdvancedAnalytics)
add_latebrake_portable_research_test(TelemetryExtendedSubsystem)
add_latebrake_portable_research_test(PhysicalSixCarAudioStage)
add_latebrake_portable_research_test(OriginalSixCarPcmSynth)
add_latebrake_portable_research_test(PhysicalVehicleSoundMix)
add_latebrake_portable_research_test(PhysicalSixCarRaceReplayAnalytics)
add_latebrake_portable_research_test(PhysicalSixCarRaceTrace)

# Every transferred domain header must be parsed by the native compiler,
# even if an individual behavior test does not currently include it.
add_latebrake_portable_research_test(ResearchRacecraftHeaderCompile)
add_latebrake_portable_research_test(ResearchTelemetryHeaderCompile)
add_latebrake_portable_research_test(ResearchAudioHeaderCompile)

# Original source-only circuit surface and six-car body mesh algorithms.
add_latebrake_portable_research_test(OriginalArmcoBarrierMesh)
add_latebrake_portable_research_test(OriginalPhysicalAsphaltSkin)
add_latebrake_portable_research_test(OriginalCircuitKerbMesh)
add_latebrake_portable_research_test(OriginalVehicleSurfaceMesh)
add_latebrake_portable_research_test(ResearchOriginalGeometryHeaderCompile)

# Imported earlier original, engine-neutral racing research retained as
# standalone source-only QA. No Unreal runner, Win64 executable or runtime
# actor binding is implied by a green test here.
add_latebrake_portable_research_test(AxleTractionBudget)
add_latebrake_portable_research_test(BrakeRoadTangent)
add_latebrake_portable_research_test(ChassisWheelGeometry)
add_latebrake_portable_research_test(CircuitStartGrid)
add_latebrake_portable_research_test(CircuitSurfaceDetail)
add_latebrake_portable_research_test(ExperimentalFleetStartPolicy)
add_latebrake_portable_research_test(FleetRoadUnionCoverage)
add_latebrake_portable_research_test(FourCornerWheelBrakes)
add_latebrake_portable_research_test(GridRivalLedger)
add_latebrake_portable_research_test(LiveSixCarStartingGrid)
add_latebrake_portable_research_test(MeasuredPlanarForwardSpeed)
add_latebrake_portable_research_test(OpposingThrottleBraking)
add_latebrake_portable_research_test(PlanarSpeedGovernor)
add_latebrake_portable_research_test(PlayerFleetRecoveryClearance)
# This test calls the repository's real engine-neutral RaceProgress API;
# link its existing implementation rather than inventing test stubs.
target_sources(latebrake_research_PlayerFleetRecoveryClearance PRIVATE
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp)
add_latebrake_portable_research_test(RaceEngineerStrategy)
add_latebrake_portable_research_test(RacingLineLayout)
add_latebrake_portable_research_test(ReverseSpeedGovernor)
add_latebrake_portable_research_test(RivalBrakeCapacityPace)
add_latebrake_portable_research_test(RivalFleetRiskSupervisor)
add_latebrake_portable_research_test(RivalFleetTraffic)
add_latebrake_portable_research_test(RivalRecoveryGrid)
add_latebrake_portable_research_test(RivalRecoveryOccupancy)
add_latebrake_portable_research_test(RivalWheelBrakeApproach)
add_latebrake_portable_research_test(RoundedCircuitRoadPlan)
add_latebrake_portable_research_test(RoundedSmoothRoadMesh)
add_latebrake_portable_research_test(ServiceBrakeCapability)
add_latebrake_portable_research_test(SixCarAggregateSafety)
add_latebrake_portable_research_test(SkidSegmentPool)
add_latebrake_portable_research_test(SprungChassisAttitudeRecovery)
add_latebrake_portable_research_test(SprungChassisDynamics)
add_latebrake_portable_research_test(SprungChassisRideHeight)
add_latebrake_portable_research_test(SprungContactBraking)
add_latebrake_portable_research_test(SprungGripReattachment)
add_latebrake_portable_research_test(SurfaceSkidTrail)
add_latebrake_portable_research_test(SuspensionMountAttitude)
add_latebrake_portable_research_test(SuspensionQaCadence)
add_latebrake_portable_research_test(SuspensionRayVelocity)
add_latebrake_portable_research_test(TrackLimitsSteward)
# The steward fixture also exercises the real race-clock penalty ledger.
target_sources(latebrake_research_TrackLimitsSteward PRIVATE
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp)
add_latebrake_portable_research_test(TractionLimitedPropulsion)
add_latebrake_portable_research_test(WheelBrakeDynamics)
add_latebrake_portable_research_test(WorldScaleCandidateRivalPilot)
add_latebrake_portable_research_test(WorldScaleCollisionRayTriangle)
add_latebrake_portable_research_test(WorldScaleRacePace)
add_latebrake_portable_research_test(WorldScaleRoundedCircuit)
add_latebrake_portable_research_test(WorldScaleSmoothCollisionRoad)

# New cross-domain source-only continuity audit; no UE5.8 gameplay claims.
add_latebrake_portable_research_test(CircuitPaceAudit)

# Detect duplicate pit-review type names across old/new source-only APIs.
add_latebrake_portable_research_test(PitCompatibility)

# Portable original 1.3-2.4km future racing levels: distinct 68-piece
# physical road plans, closed graphics ribbons and route pace forecasts.
# This does NOT cook any Unreal level, grant lap or install a Win64 game.
add_executable(latebrake_world_scale_original_circuits
    WorldScaleOriginalCircuitsTests.cpp)
target_include_directories(latebrake_world_scale_original_circuits PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_world_scale_original_circuits PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_world_scale_original_circuits PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_world_scale_original_circuits PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME WorldScaleOriginalCircuits
    COMMAND latebrake_world_scale_original_circuits)

# Six ORIGINAL road variant 3x2 grid and signed sector planes,
# without altering Unreal's active GameMode or race progress.
add_executable(latebrake_world_scale_variant_grid_and_gates
    WorldScaleVariantGridAndGatesTests.cpp)
target_include_directories(latebrake_world_scale_variant_grid_and_gates
    PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_world_scale_variant_grid_and_gates PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_world_scale_variant_grid_and_gates
        PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_world_scale_variant_grid_and_gates
        PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME WorldScaleVariantGridAndGates
    COMMAND latebrake_world_scale_variant_grid_and_gates)

# Source-only six-real-actor observation proof across all six new
# circuit geometries, with zero actual Unreal standings/lap authority.
add_executable(latebrake_world_scale_variant_fleet_continuity
    WorldScaleVariantFleetContinuityTests.cpp)
target_include_directories(latebrake_world_scale_variant_fleet_continuity
    PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_world_scale_variant_fleet_continuity
    PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_world_scale_variant_fleet_continuity
        PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_world_scale_variant_fleet_continuity
        PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME WorldScaleVariantFleetContinuity
    COMMAND latebrake_world_scale_variant_fleet_continuity)

# Conservative real-world XY measured rival control proposal per original
# variant; does not bind Chaos controls, official laps or online players.
add_executable(latebrake_world_scale_variant_rival_pilot
    WorldScaleVariantRivalPilotTests.cpp)
target_include_directories(latebrake_world_scale_variant_rival_pilot
    PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_world_scale_variant_rival_pilot
    PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_world_scale_variant_rival_pilot
        PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_world_scale_variant_rival_pilot
        PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME WorldScaleVariantRivalPilot
    COMMAND latebrake_world_scale_variant_rival_pilot)

# Same-physics-frame six-car source-only braking and following
# arbitration. No actual Unreal vehicle commands or multiplayer.
add_executable(latebrake_world_scale_variant_traffic_supervisor
    WorldScaleVariantTrafficSupervisorTests.cpp)
target_include_directories(latebrake_world_scale_variant_traffic_supervisor
    PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_world_scale_variant_traffic_supervisor PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_world_scale_variant_traffic_supervisor
        PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_world_scale_variant_traffic_supervisor
        PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME WorldScaleVariantTrafficSupervisor
    COMMAND latebrake_world_scale_variant_traffic_supervisor)

# Source-only future 1.7km original-road scene geometry. Visual-only:
# not cooked UE5.8, collision road, driver braking or official checkpoints.
add_executable(latebrake_world_scale_source_scene
    WorldScaleSourceSceneTests.cpp)
target_include_directories(latebrake_world_scale_source_scene PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_world_scale_source_scene PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_world_scale_source_scene PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_world_scale_source_scene PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME WorldScaleSourceScene
    COMMAND latebrake_world_scale_source_scene)

# Visual-only future-world-scale 1.7km road LOD. Mesh source without
# Unreal Engine rendering, cooked original circuit or Chaos collision.
add_executable(latebrake_world_scale_visual_lod
    WorldScaleVisualLodTests.cpp)
target_include_directories(latebrake_world_scale_visual_lod PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_world_scale_visual_lod PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_world_scale_visual_lod PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_world_scale_visual_lod PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME WorldScaleVisualLod
    COMMAND latebrake_world_scale_visual_lod)

# Nonphysical roadside 3-level rail/post proposals on original 1.7km
# source route. No Unreal WorldStatic safety barrier actor is built.
add_executable(latebrake_world_scale_guardrail_scene
    WorldScaleGuardrailSceneTests.cpp)
target_include_directories(latebrake_world_scale_guardrail_scene PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_world_scale_guardrail_scene PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_world_scale_guardrail_scene PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_world_scale_guardrail_scene PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME WorldScaleGuardrailScene
    COMMAND latebrake_world_scale_guardrail_scene)

# Pure C++20 512-station candidate racing corridor and pace advisory.
# No Unreal car steering, collisions, passing or lap authority.
add_executable(latebrake_world_scale_candidate_racing_line
    WorldScaleCandidateRacingLineTests.cpp)
target_include_directories(latebrake_world_scale_candidate_racing_line
    PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_world_scale_candidate_racing_line
    PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_world_scale_candidate_racing_line
        PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_world_scale_candidate_racing_line
        PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME WorldScaleCandidateRacingLine
    COMMAND latebrake_world_scale_candidate_racing_line)

# Source-only original-circuit projection: deterministic CTest smoke and
# opt-in --profile synthetic 30/60/120 Hz measurements (not UE timing).
add_executable(latebrake_world_scale_projection_profile
    WorldScaleProjectionProfileTests.cpp)
target_include_directories(latebrake_world_scale_projection_profile PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_world_scale_projection_profile PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_world_scale_projection_profile PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_world_scale_projection_profile PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME WorldScaleProjectionProfile
    COMMAND latebrake_world_scale_projection_profile)

# Conservative read-only broad phase; compare every returned field with
# the unchanged O(512) route reference, not live Unreal gameplay.
add_executable(latebrake_world_scale_projection_blocks
    WorldScaleProjectionBlockIndexTests.cpp)
target_include_directories(latebrake_world_scale_projection_blocks PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_world_scale_projection_blocks PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_world_scale_projection_blocks PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_world_scale_projection_blocks PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME WorldScaleProjectionBlocks
    COMMAND latebrake_world_scale_projection_blocks)

# Source-only opt-in A/B performance measurements with fully identical
# output regression; default CTest uses only a small deterministic smoke.
add_executable(latebrake_world_scale_projection_ab_profile
    WorldScaleProjectionABProfileTests.cpp)
target_include_directories(latebrake_world_scale_projection_ab_profile
    PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_world_scale_projection_ab_profile
    PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_world_scale_projection_ab_profile PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_world_scale_projection_ab_profile
        PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME WorldScaleProjectionABProfile
    COMMAND latebrake_world_scale_projection_ab_profile)

# Strict portable 512-source-station variable-friction lap speed solver.
# Never used as live Unreal/Chaos friction or official race evidence.
add_executable(latebrake_world_scale_variable_grip_pace
    WorldScaleVariableGripPaceTests.cpp)
target_include_directories(latebrake_world_scale_variable_grip_pace
    PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_world_scale_variable_grip_pace PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_world_scale_variable_grip_pace PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_world_scale_variable_grip_pace PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME WorldScaleVariableGripPace
    COMMAND latebrake_world_scale_variable_grip_pace)

# Optional measured-grip route constraint layered over existing dry
# world-scale rival pilot; never wired into Unreal GameMode.
add_executable(latebrake_world_scale_conservative_grip_pilot
    WorldScaleConservativeGripPilotTests.cpp)
target_include_directories(latebrake_world_scale_conservative_grip_pilot
    PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_world_scale_conservative_grip_pilot PRIVATE cxx_std_20)
if (MSVC)
    target_compile_options(latebrake_world_scale_conservative_grip_pilot PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_world_scale_conservative_grip_pilot
        PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME WorldScaleConservativeGripPilot
    COMMAND latebrake_world_scale_conservative_grip_pilot)

# Combined opt-in source-only brake/competition C++20 research tests.
# This preflight does not activate Chaos gameplay or native Win64 builds.
add_latebrake_portable_research_test(TireLoadTransferResearch)
add_latebrake_portable_research_test(BrakeForceAllocationResearch)
add_latebrake_portable_research_test(BrakeSlipModulationResearch)
add_latebrake_portable_research_test(ModulatedBrakeAllocationResearch)
add_latebrake_portable_research_test(WheelSpeedPlausibilityResearch)
add_latebrake_portable_research_test(CompetitionSource)
add_latebrake_portable_research_test(QualifyingGateTraceSource)
add_latebrake_portable_research_test(QualifyingSectorReview)
add_latebrake_portable_research_test(SeasonTitleBounds)
add_latebrake_portable_research_test(QualifyingEvidencePipeline)
add_latebrake_portable_research_test(QualifyingGridAudit)
add_latebrake_portable_research_test(QualifyingStartGridPlan)
add_latebrake_portable_research_test(ProvisionalRaceControl)

# Independent research advisories; portable only, never connected to Chaos.
# All source-only CTest registrations retain warnings-as-errors on 3 OSes.
add_latebrake_portable_research_test(JerkBrakeEnvelope)
add_latebrake_portable_research_test(PitEntrySpeedEnvelopeResearch)

# Original periodic bank/crest visual geometry for all six future tracks.
# Source-only: no Unreal/Chaos collision changes or gameplay claims.
add_latebrake_portable_research_test(WorldScaleBankedRoadPlan)

# Future-circuit bank + grade with friction-reserve closed-loop speed planner.
# Purely portable source; no real vehicle, Chaos control or race timing.
add_latebrake_portable_research_test(WorldScaleBankedPacePlan)

# Source-only off-road runoff, gravel, drainage and berm triangles.
# Absolutely no live WorldStatic collision actor or playable map changes.
add_latebrake_portable_research_test(WorldScaleRunoffTerrainPlan)

# Six real-actor source observations for bounded read-only replay.
# No fake Unreal spawn, scoring, collision, credit or saved profile authority.
add_latebrake_portable_research_test(PhysicalSixCarReplayTimeline)

# Original read-only replay camera geometry and smoothing for six genuine
# source actors; seven views, no Unreal camera, occlusion or result authority.
add_latebrake_portable_research_test(PhysicalReplayCameraDirector)

# Authenticated six-car broadcast highlights only; no official pass/rank,
# scoring, Chaos force, saved profile or deterministic replay authority.
add_latebrake_portable_research_test(PhysicalReplayRaceEvents)

# Source-only six-car highlight clips from actual motion event witnesses.
# This editor neither awards race results nor installs Unreal cameras.
add_latebrake_portable_research_test(PhysicalReplayHighlightClips)

# Original source-only six-circuit off-road 3D landscape furniture and
# proxy mesh QA; no native actor installation or physical collision.
add_latebrake_portable_research_test(WorldScaleTracksideScenePlan)

# Deterministic six-circuit source-only 3D scenery frustum and LOD draw budget.
# No GPU render, real camera occlusion, engine actors, or race clock changes.
add_latebrake_portable_research_test(WorldScaleTracksideDrawBudget)

# Observed-route 16-sector scenery prefetch, resident and cold capacity QA.
# Pure source-only predictions; never unload road collision or stream UE assets.
add_latebrake_portable_research_test(WorldScaleTracksideStreamingPlan)

# Observed physical-water source only: 256-cell rain, drainage, evaporation
# and pairwise conserved longitudinal diffusion across all six route seams.
add_latebrake_portable_research_test(WorldScaleObservedWaterFilm)

# Real-water source-only reflection and wet-sheen mesh without new road collision.
add_latebrake_portable_research_test(WorldScaleObservedPuddleVisuals)

# Source-only six-real-car mist forecast over verified measured road water.
# No collision, native particles, actual occlusion or official race impact.
add_latebrake_portable_research_test(ObservedWetSprayVisibility)

# Actual measured wet road grip across six banked tracks, with physically
# conservative closed-loop braking; never guesses grip from water film.
add_latebrake_portable_research_test(WorldScaleMeasuredWetGripPace)

# Source-only 24-wheel hydroplaning risk from actual physical tire probes
# and authenticated six-track water; never applies a tire or steering force.
add_latebrake_portable_research_test(ObservedTyreWaterContactRisk)

# Native-source six-track, event-based clean-lap/mission ledger; only local
# evidence, no unverified career rewards or official racing progression.
add_latebrake_portable_research_test(PhysicalCircuitChallengeEvidence)

# All 36 original six-car/six-track bounded setup previews; authentic
# vehicle IDs, ownership and wet grip, no Unreal physics or credit mutation.
add_latebrake_portable_research_test(SixCarCircuitSetupResearch)

# Authenticated four-wheel tire pressure/temperature/tread setup QA for 36
# original car/track combinations, without real inflation or garage changes.
add_latebrake_portable_research_test(PhysicalTyreSetupTelemetry)

# Fixed-capacity 64-frame four-wheel tire pressure and wear trend source QA.
# No live Chaos tire wear, valve correction, or career unlock authority.
add_latebrake_portable_research_test(PhysicalTyreStintTrend)

# Authentic four-wheel wear trajectory and native pit box evidence produce
# service-only forecasts without booking, tire pressure writes or awards.
add_latebrake_portable_research_test(PhysicalTyreServiceForecast)

# Six-circuit source-only nighttime floodlight photometry and bounded
# visual draw-power/road survey; no actual UE lights, shadows or physics.
add_latebrake_portable_research_test(WorldScaleNightRaceLightingPlan)

add_latebrake_portable_research_test(PhysicalWetPitStrategy)
add_latebrake_portable_research_test(PhysicalWetPitDecisionGate)
add_latebrake_portable_research_test(PhysicalSixCarPitCorridor)
# Three disjoint, previously authored sibling research tests from PR #425.
# This integration does not confer native pit, wet-grip or race authority.

# Physical original lamp, road-water and six-car night safety estimate;
# no real occlusion, native braking, car collision or race-control claims.
add_latebrake_portable_research_test(PhysicalNightWetVisibilityAudit)

# Exact recorded 32-frame native water-film provenance ring, bounded replay,
# no interpolation for physics and explicit no-extrapolation audit.
add_latebrake_portable_research_test(PhysicalWaterFrameArchive)

# Source-verified four actual brake rotors for six original racing cars;
# conservative fade/wear diagnosis, never native braking or garage credits.
add_latebrake_portable_research_test(PhysicalBrakeThermalReview)

# Verified six-car original night/wet evidence ring with stable digests.
add_latebrake_portable_research_test(PhysicalRaceWeatherEventJournal)
# Time-integrated source-only racing engineer wet/night exposure analysis.
add_latebrake_portable_research_test(PhysicalRaceWeatherInsight)

# Genuine six-car wet driving source observations with true road projection,
# measured friction, physical continuity and a fixed 96-frame trace ring.
add_latebrake_portable_research_test(PhysicalWetLapTrace)
# Time-weighted 16-sector source-only race engineer review for six cars.
add_latebrake_portable_research_test(PhysicalWetLapRaceEngineer)
# Independently witnessed route, full-vehicle asphalt sweep, and tire grip
# evidence. Engine-neutral presentation/research only; not race authority.
add_latebrake_portable_research_test(SixCarRouteContinuityAudit)
add_latebrake_portable_research_test(WorldScaleSweptEnvelope)
add_latebrake_portable_research_test(ObservedGripFusion)

# Read-only source pace intervals and four reference sectors.
add_latebrake_portable_research_test(WorldScaleVariantReferenceTiming)

# Portable source-only car appearance, articulated meshes and OBJ previews.
add_latebrake_portable_research_test(CircuitLightingPreview)
add_latebrake_portable_research_test(FrontLampRig)
add_latebrake_portable_research_test(GarageAppearance)
add_latebrake_portable_research_test(GarageGalleryCursor)
add_latebrake_portable_research_test(GarageShowroomPresentation)
add_latebrake_portable_research_test(GarageVisualTransition)
add_latebrake_portable_research_test(OriginalMeshBuildTelemetry)
add_latebrake_portable_research_test(OriginalVehicleAnimatedWheels)
add_latebrake_portable_research_test(OriginalVehicleObjPreview)
add_latebrake_portable_research_test(OriginalVehicleRenderSections)
add_latebrake_portable_research_test(OriginalVehicleTintMaterialPolicy)
add_latebrake_portable_research_test(VehicleRearSignalRenderRig)
add_latebrake_portable_research_test(VisualPlaytestReadout)
add_executable(latebrake_original_obj_preview ../../Tools/OriginalVehicleObjPreview.cpp)
target_include_directories(latebrake_original_obj_preview PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_original_obj_preview PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(latebrake_original_obj_preview PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_original_obj_preview PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

# Main integration: sequential garage purchase planning.
add_latebrake_portable_research_test(GaragePurchasePlanner)

# Main integration: adaptive original-vehicle showroom camera.
add_latebrake_portable_research_test(OriginalVehicleShowroomCamera)

# Cached signed reference clock with invertible source timing.
add_latebrake_portable_research_test(WorldScaleVariantReferenceClock)

# Real ordered gate timings, linked to production RaceProgress.
add_executable(latebrake_measured_lap_split_reference_tests
    MeasuredLapSplitReferenceTests.cpp
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp)
target_include_directories(latebrake_measured_lap_split_reference_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_measured_lap_split_reference_tests PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(latebrake_measured_lap_split_reference_tests PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_measured_lap_split_reference_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME MeasuredLapSplitReference COMMAND latebrake_measured_lap_split_reference_tests)

# Read-only projection of the issued checkpoint comparison.
add_executable(latebrake_measured_lap_debrief_tests
    MeasuredLapDebriefTests.cpp
    ../../Source/Latebrake/Private/Racing/MeasuredLapDebrief.cpp)
target_include_directories(latebrake_measured_lap_debrief_tests PRIVATE ../../Source/Latebrake/Public)
target_compile_features(latebrake_measured_lap_debrief_tests PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(latebrake_measured_lap_debrief_tests PRIVATE /W4 /WX /UNDEBUG)
else()
    target_compile_options(latebrake_measured_lap_debrief_tests PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
endif()
add_test(NAME MeasuredLapDebrief COMMAND latebrake_measured_lap_debrief_tests)

# Crease-aware render and OBJ shading frames.
add_latebrake_portable_research_test(OriginalVehicleSurfaceShading)

# Read-only garage/HUD/original mesh policies and real portable regressions.
# These do not imply a UE5.8 cooked runtime, user input integration, or GPU QA.
add_latebrake_portable_research_test(HudDetailTextFlow)
add_latebrake_portable_research_test(HudInstrumentDriveBadge)
add_latebrake_portable_research_test(HudMenuReadablePanel)
add_latebrake_portable_research_test(NitroHudReadout)
add_latebrake_portable_research_test(GarageEquipUi)
add_latebrake_portable_research_test(GarageInputFocus)
add_latebrake_portable_research_test(OriginalVehicleIndexedRender)
add_latebrake_portable_research_test(OriginalVehicleRenderCache)
add_latebrake_portable_research_test(ProfileSaveWriteGuard)
add_latebrake_portable_research_test(BestLapGhostYawContinuity)
add_latebrake_portable_research_test(RaceSessionCrossSystemSafety)
# This integration test calls real non-inline race-clock functions.
target_sources(latebrake_research_RaceSessionCrossSystemSafety PRIVATE
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp)
add_latebrake_portable_research_test(RivalPassGateRetry)
add_latebrake_portable_research_test(HudIntegratedReadouts)
add_latebrake_portable_research_test(HudIntegratedViewportSafety)

# Windows top-down preview helpers are pure C++20 source; compile their
# runtime policies on all platforms even when the Win32 EXE is not built.
function(add_latebrake_preview_policy_test suffix)
    add_latebrake_portable_research_test(${suffix})
    target_include_directories("latebrake_research_${suffix}"
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../Experiments/Win32Preview")
endfunction()
add_latebrake_preview_policy_test(PreviewDrivingCoach)
add_latebrake_preview_policy_test(PreviewGarageBottomAction)
add_latebrake_preview_policy_test(PreviewGaragePurchaseConsent)
add_latebrake_preview_policy_test(PreviewGarageSelection)
add_latebrake_preview_policy_test(PreviewGarageStyle)
add_latebrake_preview_policy_test(PreviewKeyboardFocusGuard)
add_latebrake_preview_policy_test(PreviewRaceTimeText)
add_latebrake_preview_policy_test(PreviewSettingsPersistence)
add_latebrake_preview_policy_test(PreviewViewportMath)

# Six-car lifecycle, independent of native actor spawning.
add_latebrake_portable_research_test(ExperimentalFleetAttempt)

# Portable player control profiles, rebinding, calibration and accessibility.
# Source-only policy and regression; no native device/UE qualification claim.
add_latebrake_portable_research_test(AccessibilityAdversarial)
add_latebrake_portable_research_test(AccessibilityAuditDiagnostics)
add_latebrake_portable_research_test(AccessibilityAxisCalibration)
add_latebrake_portable_research_test(AccessibilityBindingProfile)
add_latebrake_portable_research_test(AccessibilityCaptureEditor)
add_latebrake_portable_research_test(AccessibilityDeviceRuntime)
add_latebrake_portable_research_test(AccessibilityPreferencesAssist)
add_latebrake_portable_research_test(AccessibilityProfileCodec)
add_latebrake_portable_research_test(AccessibilityRuntimeIntegration)

# Extended accessibility/control-quality regression coverage.
add_latebrake_portable_research_test(AccessibilityActionMetadata)
add_latebrake_portable_research_test(AccessibilityContinuityPreview)
add_latebrake_portable_research_test(AccessibilityHoldConfirmation)
add_latebrake_portable_research_test(AccessibilityLongRunStress)
add_latebrake_portable_research_test(AccessibilityPresetMenu)
add_latebrake_portable_research_test(AccessibilityQuality)
add_latebrake_portable_research_test(AccessibilityRecoveryStore)
add_latebrake_portable_research_test(AccessibilityResetPlan)
add_latebrake_portable_research_test(AccessibilityTouchAnnouncement)
add_latebrake_portable_research_test(AccessibilityUsageReadiness)
add_latebrake_portable_research_test(AccessibilityWizardArbitration)

# Accessible presentation: redundant cues, captions, focus, HUD and motion safety.
# Portable source policy only; no native rendering or certification claim.
add_latebrake_portable_research_test(AccessibilityActionPrompt)
add_latebrake_portable_research_test(AccessibilityColorContrast)
add_latebrake_portable_research_test(AccessibilityFlashSafety)
add_latebrake_portable_research_test(AccessibilityHudLayout)
add_latebrake_portable_research_test(AccessibilityMenuFocus)
add_latebrake_portable_research_test(AccessibilityMotionPresentation)
add_latebrake_portable_research_test(AccessibilityOneHandOverlay)
add_latebrake_portable_research_test(AccessibilityPresentationAudit)
add_latebrake_portable_research_test(AccessibilityPresentationDiagnostics)
add_latebrake_portable_research_test(AccessibilityPresentationEvidence)
add_latebrake_portable_research_test(AccessibilityPresentationLongRun)
add_latebrake_portable_research_test(AccessibilityPresentationRuntime)
add_latebrake_portable_research_test(AccessibilityPromptHistory)
add_latebrake_portable_research_test(AccessibilityRaceSnapshot)
add_latebrake_portable_research_test(AccessibilityStatusText)
add_latebrake_portable_research_test(AccessibilitySubtitlePresentation)
add_latebrake_portable_research_test(AccessibilityVisualCue)

# Read-only physical six-car telemetry review and replay evidence.
# Extracted portable observer layer; no race authority or native UE claim.
add_latebrake_portable_research_test(PhysicalRaceTelemetryCore)
add_latebrake_portable_research_test(PhysicalRaceTelemetryHistory)
add_latebrake_portable_research_test(PhysicalRaceIncidentPassPackOrder)
add_latebrake_portable_research_test(PhysicalRaceHealthQualityPaceCoach)
add_latebrake_portable_research_test(PhysicalRaceEvidenceReplay)
add_latebrake_portable_research_test(PhysicalRaceSessionReview)
add_latebrake_portable_research_test(PhysicalRaceTelemetryRegression)
add_latebrake_portable_research_test(PhysicalRaceTelemetryLongRun)
add_latebrake_portable_research_test(PhysicalRaceTelemetryBoundary)

# Proven read-only portable driving-coach evidence models imported from the
# unmerged experimental branch; no native game-play integration here.
add_latebrake_portable_research_test(DrivingCoachInsights)
add_latebrake_portable_research_test(DrivingCoachReview)
add_latebrake_portable_research_test(DrivingCoachFocusAreas)
add_latebrake_portable_research_test(DrivingCoachPracticeGoals)
add_latebrake_portable_research_test(DrivingCoachSectorJournal)
add_latebrake_portable_research_test(DrivingCoachSectorOverview)
add_latebrake_portable_research_test(DrivingCoachSectorComparison)

# Source-only bounded practice setup, experiment and gate-reference models.
add_latebrake_portable_research_test(PracticeAttemptSeries)
add_latebrake_portable_research_test(PracticeExperimentPlan)
add_latebrake_portable_research_test(PracticeGateReference)
add_latebrake_portable_research_test(PracticeLaunchPreview)
add_latebrake_portable_research_test(PracticeSessionHistory)
add_latebrake_portable_research_test(PracticeSetupAnalysisCache)
add_latebrake_portable_research_test(PracticeSetupCatalogue)
add_latebrake_portable_research_test(PracticeTrialSetup)

# Bounded source-only career, Garage and menu planning models (no UE certification).
add_latebrake_portable_research_test(CameraMotionPreference)
add_latebrake_portable_research_test(CareerCatalogue)
add_latebrake_portable_research_test(CareerEventCards)
add_latebrake_portable_research_test(CareerMenuSelection)
add_latebrake_portable_research_test(CareerRoadmap)
add_latebrake_portable_research_test(GarageAppearanceGlyph)
add_latebrake_portable_research_test(GarageAppearancePalette)
add_latebrake_portable_research_test(GarageBudgetAdvisor)
add_latebrake_portable_research_test(GarageLookEditHistory)
add_latebrake_portable_research_test(GarageLookShareCode)
add_latebrake_portable_research_test(GaragePaletteLegibility)
add_latebrake_portable_research_test(GaragePaletteNavigation)
add_latebrake_portable_research_test(GaragePointerArbitration)
add_latebrake_portable_research_test(GaragePurchasePanel)
add_latebrake_portable_research_test(GarageShowroomLane)
add_latebrake_portable_research_test(GarageShowroomQuickView)
add_latebrake_portable_research_test(GarageShowroomSchematic)
add_latebrake_portable_research_test(GarageVehicleCards)
add_latebrake_portable_research_test(HudButtonCaptionFit)
add_latebrake_portable_research_test(HudScalePreference)
add_latebrake_portable_research_test(HudTelemetryPriority)
add_latebrake_portable_research_test(MainMenuDashboard)
add_latebrake_portable_research_test(PracticeTrialPanel)
add_latebrake_portable_research_test(QuickRaceChoicePanel)
add_latebrake_portable_research_test(SettingsMenuPanel)

# Offline read-only source motion, setup and frame geometry analysis.
add_latebrake_portable_research_test(DriveCommandTrace)
add_latebrake_portable_research_test(GhostSetupGuard)
add_latebrake_portable_research_test(OriginalVehicleMaterialFinish)
add_latebrake_portable_research_test(OriginalVehicleRoofStripe)
add_latebrake_portable_research_test(PlanarFootprintSweep)
add_latebrake_portable_research_test(PlayerLapMotionJournal)
add_latebrake_portable_research_test(PlayerSectorMotionReview)
add_latebrake_portable_research_test(WholeRaceLapHistory)


# Source-only coach CSV integration: portable parser and historical stats agree.
function(add_latebrake_coach_csv_regression suffix)
    set(target "latebrake_coach_csv_${suffix}")
    add_executable(${target} "${suffix}Tests.cpp"
        ../../Source/Latebrake/Private/Racing/DrivingSessionStats.cpp)
    target_include_directories(${target} PRIVATE ../../Source/Latebrake/Public)
    target_compile_features(${target} PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME "CoachCsv${suffix}" COMMAND ${target})
endfunction()
add_latebrake_coach_csv_regression(CoachCsvBatch)
add_latebrake_coach_csv_regression(CoachCsvBatchPairs)
add_latebrake_coach_csv_regression(CoachCsvComparison)
add_latebrake_coach_csv_regression(CoachCsvPolicy)
add_latebrake_coach_csv_regression(CoachCsvQuality)
add_latebrake_coach_csv_regression(CoachCsvWindowAudit)
add_latebrake_coach_csv_regression(DrivingCoachIntegrity)
add_latebrake_coach_csv_regression(DrivingSessionCoachIntegration)

add_executable(latebrake_coach_telemetry_inspector
    ../../Tools/CoachTelemetry/CoachTelemetryInspector.cpp
    ../../Source/Latebrake/Private/Racing/DrivingSessionStats.cpp)
target_include_directories(latebrake_coach_telemetry_inspector PRIVATE
    ../../Source/Latebrake/Public)
target_compile_features(latebrake_coach_telemetry_inspector PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(latebrake_coach_telemetry_inspector PRIVATE /W4 /WX)
else()
    target_compile_options(latebrake_coach_telemetry_inspector PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME CoachCsvInspectorIntegration COMMAND ${CMAKE_COMMAND} -E env
        "LATEBRAKE_COACH_INSPECTOR=$<TARGET_FILE:latebrake_coach_telemetry_inspector>"
        "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../Editor/CoachCsvCliIntegrationTests.py")
endif()

# Practice review objects inspect the real portable race state; no fake lap math.
foreach(name IN ITEMS PracticeAttemptSeries PracticeExperimentPlan
    PracticeGateReference PracticeLaunchPreview PracticeSessionHistory
    PracticeSetupAnalysisCache PracticeSetupCatalogue PracticeTrialSetup)
    target_sources(latebrake_research_${name} PRIVATE
        ../../Source/Latebrake/Private/Racing/RaceProgress.cpp)
endforeach()
# Whole-race end-to-end receipt tests exercise the same non-header-only
# current race clock; link production code rather than providing test stubs.
target_sources(latebrake_research_WholeRaceLapHistory PRIVATE
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp)

# Standalone source-only fleet observation and presentation regression suites.
# Native six-car runtime remains unmerged; these tests confer no race authority.
add_latebrake_portable_research_test(ExperimentalFleetLiveRecovery)
add_latebrake_portable_research_test(FleetDecisionJournal)
add_latebrake_portable_research_test(FleetFrameAuthority)
add_latebrake_portable_research_test(FleetGateTimingJournal)
add_latebrake_portable_research_test(FleetGridPresentation)
add_latebrake_portable_research_test(FleetHeadwayGovernor)
add_latebrake_portable_research_test(FleetLineAim)
add_latebrake_portable_research_test(FleetPaceReview)
add_latebrake_portable_research_test(FleetPassingLane)
add_latebrake_portable_research_test(FleetPlayerTraffic)
add_latebrake_portable_research_test(FleetQueueDeferral)
add_latebrake_portable_research_test(FleetRaceReview)
add_latebrake_portable_research_test(FleetReplayCapture)
add_latebrake_portable_research_test(FleetReplayPanel)
add_latebrake_portable_research_test(FleetSlipstreamDraft)
add_latebrake_portable_research_test(FleetStartupWatchdog)
add_latebrake_portable_research_test(GarageCatalogCache)
add_latebrake_portable_research_test(GarageComparisonPanel)
add_latebrake_portable_research_test(GarageLookPresets)
add_latebrake_portable_research_test(GarageUnlockRoutePanel)
add_latebrake_portable_research_test(HudDriveCommandPanel)
add_latebrake_portable_research_test(HudRaceRadar)
add_latebrake_portable_research_test(HudRaceStatusPanel)
add_latebrake_portable_research_test(LapMotionResultsPanel)
add_latebrake_portable_research_test(PracticeGateResultsPanel)
add_latebrake_portable_research_test(ProfileOverviewPanel)
add_latebrake_portable_research_test(RaceResultsOverview)
add_latebrake_portable_research_test(SectorMotionResultsPanel)
target_sources(latebrake_research_RaceResultsOverview PRIVATE
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp)

# Non-shipping, source-only log analyzers. The fixtures are synthetic,
# and their acceptance never counts as a native UE5.8/Win64 playtest.
if(Python3_Interpreter_FOUND)
    add_test(NAME OfflineFleetAuditParser COMMAND
        "${Python3_EXECUTABLE}" -m unittest discover
        -s "${CMAKE_CURRENT_SOURCE_DIR}/../Editor" -p "FleetAuditLogTests.py")
    add_test(NAME OfflineSectorMotionAuditParser COMMAND
        "${Python3_EXECUTABLE}" -m unittest discover
        -s "${CMAKE_CURRENT_SOURCE_DIR}/../Editor" -p "SectorMotionAuditTests.py")
endif()

# Read-only source evidence models: no native driver or gameplay authority.
add_latebrake_portable_research_test(RivalNearMerge)
add_latebrake_portable_research_test(GateAwareRacePace)
add_latebrake_portable_research_test(PitServiceJournal)
add_latebrake_portable_research_test(TrackLimitsMotionAdmission)
add_latebrake_portable_research_test(TrackLimitsSession)
target_sources(latebrake_research_GateAwareRacePace PRIVATE
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp)
target_sources(latebrake_research_TrackLimitsSession PRIVATE
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp)

# Source-only original asphalt and arcade contact audit; no fake tire load.
add_latebrake_portable_research_test(ArcadeSkidRoadGeometry)
add_latebrake_portable_research_test(ArcadeSkidProbeObservation)
add_latebrake_portable_research_test(ArcadeSkidGeometryIntegration)


# Portable control/accessibility profile stack (engine-independent).
add_latebrake_portable_research_test(InputControlProfileCore)
add_latebrake_portable_research_test(InputAxisCalibration)
add_latebrake_portable_research_test(InputProfileCodec)
add_latebrake_portable_research_test(InputDeviceArbitration)
add_latebrake_portable_research_test(InputPipelineAndRepeat)
add_latebrake_portable_research_test(InputProfileEditing)
add_latebrake_portable_research_test(InputControlStress)
add_latebrake_portable_research_test(InputBindingCaptureFrame)
add_latebrake_portable_research_test(InputProfileLibraryFocus)

# Experimental engine-independent controls evidence research (no live input authority).
add_latebrake_portable_research_test(ControlsAccessibilityPersistence)
add_latebrake_portable_research_test(ControlsAllHeaders)
add_latebrake_portable_research_test(ControlsBindingRebinding)
add_latebrake_portable_research_test(ControlsCalibrationDevice)
add_latebrake_portable_research_test(ControlsEvidenceBoundary)
add_latebrake_portable_research_test(ControlsEvidenceFailover)
add_latebrake_portable_research_test(ControlsEvidenceReplay)
add_latebrake_portable_research_test(ControlsFoundation)
add_latebrake_portable_research_test(ControlsLongRun)
add_latebrake_portable_research_test(ControlsPersistence)
add_latebrake_portable_research_test(ControlsReliabilityDiagnostics)
add_latebrake_portable_research_test(ControlsRoutingSafety)
add_latebrake_portable_research_test(ControlsSystemIntegration)

# Independent proof of service axle receipt and pressure behavior.
# Link the engine-neutral production translation unit; no Unreal mocks.
add_latebrake_portable_research_test(SimulationAxleBrakes)
target_sources(latebrake_research_SimulationAxleBrakes PRIVATE
    ../../Source/Latebrake/Private/Vehicles/SimulationAxleBrakes.cpp)

# Simulation rival pass-return tests link the actual portable policy.
add_latebrake_portable_research_test(RivalPassReturnStrategy)
target_sources(latebrake_research_RivalPassReturnStrategy PRIVATE
    ../../Source/Latebrake/Private/AI/RivalPassReturnStrategy.cpp)

# Portable drivetrain tests run the actual drive-delivery translation unit.
add_latebrake_portable_research_test(SimulationDriveDelivery)
target_sources(latebrake_research_SimulationDriveDelivery PRIVATE
    ../../Source/Latebrake/Private/Vehicles/SimulationDriveDelivery.cpp)

# Engine-neutral rival route preview; exercise actual production pacing code.
add_latebrake_portable_research_test(RivalRoutePacePreview)
target_sources(latebrake_research_RivalRoutePacePreview PRIVATE
    ../../Source/Latebrake/Private/AI/RivalRoutePacePreview.cpp)

# Exercise only authored source/projection behavior; the Chaos pawn is separate.
add_latebrake_portable_research_test(SimulationSurfaceResponse)
target_sources(latebrake_research_SimulationSurfaceResponse PRIVATE
    ../../Source/Latebrake/Private/Vehicles/SimulationSurfaceResponse.cpp
    ../../Source/Latebrake/Private/Vehicles/SimulationAxleBrakes.cpp)

# Report actual provider behaviour; no mocks substitute for local headway.
add_latebrake_portable_research_test(RivalLocalHeadway)
target_sources(latebrake_research_RivalLocalHeadway PRIVATE
    ../../Source/Latebrake/Private/AI/RivalLocalHeadway.cpp)

# Modeled thermal network plus real accepted footprint. Neither source
# imports Unreal, and these tests confer no wheel or measured heat authority.
add_latebrake_portable_research_test(SimulationTireThermal)
target_sources(latebrake_research_SimulationTireThermal PRIVATE
    ../../Source/Latebrake/Private/Vehicles/SimulationTireThermal.cpp
    ../../Source/Latebrake/Private/Vehicles/SimulationSurfaceResponse.cpp)

# Compile the actual measured-lateral-intent provider, never a substitute.
add_latebrake_portable_research_test(RivalPassIntentArbiter)
target_sources(latebrake_research_RivalPassIntentArbiter PRIVATE
    ../../Source/Latebrake/Private/AI/RivalPassIntentArbiter.cpp)

# Test measured front steering authority with the actual production solver.
add_latebrake_portable_research_test(SimulationSteeringAuthority)
target_sources(latebrake_research_SimulationSteeringAuthority PRIVATE
    ../../Source/Latebrake/Private/Vehicles/SimulationSteeringAuthority.cpp)

# Portable brake tangent tests link the measured grade adapter.
add_latebrake_portable_research_test(SimulationBrakeGrade)
target_sources(latebrake_research_SimulationBrakeGrade PRIVATE
    ../../Source/Latebrake/Private/Vehicles/SimulationBrakeGrade.cpp)

# Run the production authored-bay courtesy provider without Unreal.
add_latebrake_portable_research_test(RivalPitMergeCourtesy)
target_sources(latebrake_research_RivalPitMergeCourtesy PRIVATE
    ../../Source/Latebrake/Private/AI/RivalPitMergeCourtesy.cpp)

# Compile the production opponent-placement continuity gate.
add_latebrake_portable_research_test(RivalOpponentEpoch)
target_sources(latebrake_research_RivalOpponentEpoch PRIVATE
    ../../Source/Latebrake/Private/AI/RivalOpponentEpoch.cpp)

# Direction uses the same admitted rear contact helper as drive delivery.
add_latebrake_portable_research_test(SimulationDirectionChange)
target_sources(latebrake_research_SimulationDirectionChange PRIVATE
    ../../Source/Latebrake/Private/Vehicles/SimulationDirectionChange.cpp
    ../../Source/Latebrake/Private/Vehicles/SimulationDriveDelivery.cpp)

# Compile actual authored shallow road-edge reentry provider.
add_latebrake_portable_research_test(RivalRoadEdgeReentry)
target_sources(latebrake_research_RivalRoadEdgeReentry PRIVATE
    ../../Source/Latebrake/Private/AI/RivalRoadEdgeReentry.cpp)

# Check exact integrated speed authority and real opposite-pedal priority.
add_latebrake_portable_research_test(SimulationSpeedAuthority)
target_sources(latebrake_research_SimulationSpeedAuthority PRIVATE
    ../../Source/Latebrake/Private/Vehicles/SimulationSpeedAuthority.cpp
    ../../Source/Latebrake/Private/Vehicles/SimulationDirectionChange.cpp
    ../../Source/Latebrake/Private/Vehicles/SimulationDriveDelivery.cpp)

# Check measured local Simulation visit admission and original pit timer.
add_latebrake_portable_research_test(SimulationPitService)
target_sources(latebrake_research_SimulationPitService PRIVATE
    ../../Source/Latebrake/Private/Vehicles/SimulationPitService.cpp)

# Compile the real guarded turn transition provider in portable fixtures.
add_latebrake_portable_research_test(RivalVerifiedTurnHandoff)
target_sources(latebrake_research_RivalVerifiedTurnHandoff PRIVATE
    ../../Source/Latebrake/Private/AI/RivalVerifiedTurnHandoff.cpp)

# Exercise actual contact handback with the existing governor and pit provider.
add_latebrake_portable_research_test(SimulationImpactRecovery)
target_sources(latebrake_research_SimulationImpactRecovery PRIVATE
    ../../Source/Latebrake/Private/Vehicles/SimulationImpactRecovery.cpp
    ../../Source/Latebrake/Private/Vehicles/SimulationSpeedAuthority.cpp
    ../../Source/Latebrake/Private/Vehicles/SimulationPitService.cpp)

# Compile the neutral finish-plane provider without the Unreal runtime.
add_latebrake_portable_research_test(RivalFinishClearance)
target_sources(latebrake_research_RivalFinishClearance PRIVATE
    ../../Source/Latebrake/Private/AI/RivalFinishClearance.cpp)

# Compile the live qualified Arcade/Simulation rival preset bridge.
add_latebrake_portable_research_test(RivalHandlingBridge)
target_sources(latebrake_research_RivalHandlingBridge PRIVATE
    ../../Source/Latebrake/Private/AI/RivalHandlingBridge.cpp)

# Exercise the actual single-rival measured rear courtesy provider.
add_latebrake_portable_research_test(RivalRearCourtesy)
target_sources(latebrake_research_RivalRearCourtesy PRIVATE
    ../../Source/Latebrake/Private/AI/RivalRearCourtesy.cpp)

# Compile measured obstruction history against the same authored slab geometry.
add_latebrake_portable_research_test(RivalObstructionHistory)
target_sources(latebrake_research_RivalObstructionHistory PRIVATE
    ../../Source/Latebrake/Private/AI/RivalObstructionHistory.cpp)

# Verify launch admission against the production provider in the portable suite.
add_latebrake_portable_research_test(SimulationLaunchAdmission)
target_sources(latebrake_research_SimulationLaunchAdmission PRIVATE
    ../../Source/Latebrake/Private/Vehicles/SimulationLaunchAdmission.cpp)

# Verify the supplied axle continuity model in the portable suite.
add_latebrake_portable_research_test(SimulationAxleLoadContinuity)
target_sources(latebrake_research_SimulationAxleLoadContinuity PRIVATE
    ../../Source/Latebrake/Private/Vehicles/SimulationAxleLoadContinuity.cpp)

# Compile the authored intersection arrival and throttle advisory provider.
add_latebrake_portable_research_test(RivalJunctionConflictPace)
target_sources(latebrake_research_RivalJunctionConflictPace PRIVATE
    ../../Source/Latebrake/Private/AI/RivalJunctionConflictPace.cpp)

# Compile the measured contact handback and original throttle-filter control.
add_latebrake_portable_research_test(RivalLandingHandback)
target_sources(latebrake_research_RivalLandingHandback PRIVATE
    ../../Source/Latebrake/Private/AI/RivalLandingHandback.cpp)

add_latebrake_portable_research_test(SimulationYawSaturation)
target_sources(latebrake_research_SimulationYawSaturation PRIVATE
    ../../Source/Latebrake/Private/Vehicles/SimulationYawSaturation.cpp
)

# Compile grid launch metering against the actual two marked starter slots.
add_latebrake_portable_research_test(RivalGridLaunchExposure)
target_sources(latebrake_research_RivalGridLaunchExposure PRIVATE
    ../../Source/Latebrake/Private/AI/RivalGridLaunchExposure.cpp)

add_latebrake_portable_research_test(SimulationPowerReapplication)
target_sources(latebrake_research_SimulationPowerReapplication PRIVATE
    ../../Source/Latebrake/Private/Vehicles/SimulationPowerReapplication.cpp
    ../../Source/Latebrake/Private/Vehicles/SimulationDriveDelivery.cpp
)

# Compile the verified post-placement alternate corridor strategy.
add_latebrake_portable_research_test(RivalRecoveryCorridorHandoff)
target_sources(latebrake_research_RivalRecoveryCorridorHandoff PRIVATE
    ../../Source/Latebrake/Private/AI/RivalRecoveryCorridorHandoff.cpp)

# Exercise the full measured oncoming corridor and checked live state machine.
add_latebrake_portable_research_test(RivalOncomingYield)
target_sources(latebrake_research_RivalOncomingYield PRIVATE
    ../../Source/Latebrake/Private/AI/RivalOncomingCorridor.cpp
    ../../Source/Latebrake/Private/AI/RivalOncomingYield.cpp)

# Compile verified gate-to-gate speed history and its optional metering.
add_latebrake_portable_research_test(RivalObservedSectorPace)
target_sources(latebrake_research_RivalObservedSectorPace PRIVATE
    ../../Source/Latebrake/Private/AI/RivalSectorPaceHistory.cpp
    ../../Source/Latebrake/Private/AI/RivalObservedSectorPace.cpp)

# Compile developer strategy receipts without the Unreal logger or game clock.
add_latebrake_portable_research_test(RivalStrategyDecisionAudit)
target_sources(latebrake_research_RivalStrategyDecisionAudit PRIVATE
    ../../Source/Latebrake/Private/AI/RivalStrategyDecisionAudit.cpp)

# Compile the live leader observation and supplemental closing-gap governor.
add_latebrake_portable_research_test(RivalLeaderBrakeWave)
target_sources(latebrake_research_RivalLeaderBrakeWave PRIVATE
    ../../Source/Latebrake/Private/AI/RivalLeaderDecelerationEvidence.cpp
    ../../Source/Latebrake/Private/AI/RivalLeaderBrakeWave.cpp)

# Compile measured pit ingress and candidate passing reservation separately from egress.
add_latebrake_portable_research_test(RivalPitBerthPassReservation)
target_sources(latebrake_research_RivalPitBerthPassReservation PRIVATE
    ../../Source/Latebrake/Private/AI/RivalPitBerthEvidence.cpp
    ../../Source/Latebrake/Private/AI/RivalPitBerthPassReservation.cpp)

# Portable Simulation-only rival starter-slot proof.
add_latebrake_portable_research_test(RivalGridStartAdmission)
target_sources(latebrake_research_RivalGridStartAdmission PRIVATE
    ../../Source/Latebrake/Private/AI/RivalGridStartAdmission.cpp)

# Coupled longitudinal/lateral friction-circle, weight-transfer, surface-blend,
# and reverse/neutral transmission interlock verification.
add_latebrake_portable_research_test(VehicleTractionStabilitySolver)
target_sources(latebrake_research_VehicleTractionStabilitySolver PRIVATE
    ../../Source/Latebrake/Private/Vehicles/VehicleTractionStabilitySolver.cpp)

# Deterministic grip/grade-aware corner braking, track-limit clamping,
# collision-risk overtake arbitration, and unstable-state recovery.
add_latebrake_portable_research_test(RivalRacecraftPlanner)
target_sources(latebrake_research_RivalRacecraftPlanner PRIVATE
    ../../Source/Latebrake/Private/AI/RivalRacecraftPlanner.cpp)

# Replay discontinuity/session-reset accounting and race progression reliability.
add_latebrake_portable_research_test(TelemetryReplayReliability)
target_sources(latebrake_research_TelemetryReplayReliability PRIVATE
    ../../Source/Latebrake/Private/Racing/RaceProgress.cpp)
