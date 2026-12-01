#!/usr/bin/env python3
"""Offline, source-only recorder for hands-on LateBrake Windows playtest QA.

This tool NEVER launches or qualifies a game. It links user-authored manual
observations to a previously captured private runtime receipt and recomputes
candidate EXE/manifest SHA256 and the entire sealed cooked file tree. It
cannot prove genuine Unreal provenance,
rendering, input handling, physical hardware, or release readiness.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

from candidate_file_integrity import MAX_MANIFEST_BYTES, require_unlinked_path, verify_candidate_archive
import garage_native_qa as garage
from AnalyzeRaceAudit import MAX_LOG_BYTES, RaceAuditError, analyze_race_audit

SCHEMA = 1
CHECKS = (
    "scene_and_circuit_visible",
    "car_physics_and_forward_motion",
    "brake_and_reverse",
    "steering_and_camera",
    "go_lights_and_checkpoint_order",
    "pause_focus_and_restart",
    "recovery_and_time_penalty",
    "results_and_save_reload",
    "windows_framerate_and_stability",
)
RESULTS = frozenset(("pass", "fail", "not_tested"))
MAX_JSON_BYTES = 128 * 1024
WARN = (
    "SELF-REPORTED, UNVERIFIED: this file is not engine build provenance, "
    "independent gameplay qualification or a playable release certificate."
)


def fail(message: str) -> None:
    raise ValueError(message)


def unique_pairs(pairs: list[tuple[str, object]]) -> dict[str, object]:
    result: dict[str, object] = {}
    for key, value in pairs:
        if key in result:
            fail(f"Duplicate JSON property: {key}")
        result[key] = value
    return result


def read_json_snapshot(path: Path) -> tuple[dict, str]:
    """Parse and hash the same bounded byte snapshot of private evidence."""
    path = path.absolute()
    require_unlinked_path(path)
    if not path.is_file() or path.stat().st_size > MAX_JSON_BYTES:
        fail(f"Missing or oversized JSON input: {path}")
    with path.open("rb") as stream:
        raw = stream.read(MAX_JSON_BYTES + 1)
    if len(raw) > MAX_JSON_BYTES:
        fail(f"Oversized JSON input: {path}")
    data = json.loads(raw.decode("utf-8-sig"), object_pairs_hook=unique_pairs)
    if not isinstance(data, dict):
        fail("Expected a JSON object.")
    return data, hashlib.sha256(raw).hexdigest()


def read_json(path: Path) -> dict:
    return read_json_snapshot(path)[0]


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def require_hash(value: object, label: str) -> str:
    if not isinstance(value, str) or not re.fullmatch(r"[0-9a-fA-F]{64}", value):
        fail(f"{label} must be a SHA256 hexadecimal digest.")
    return value.lower()


def verify_runtime_log(receipt_file: Path, receipt: dict, candidate_root: Path) -> bool:
    """Bind schema-2 receipts to exact log bytes, never to gameplay success.

    Historical schema-1 receipts are accepted for review, but never claim
    log integrity. A legitimate failed launch may have no log at all.
    """
    if receipt["schema_version"] == 1:
        return False
    raw_path = receipt.get("unreal_log_path")
    if not isinstance(raw_path, str) or not raw_path:
        fail("Schema-2 runtime log path is required.")
    raw_log = Path(raw_path)
    if not raw_log.is_absolute():
        fail("Runtime log path must be absolute.")
    # The runtime runner places the log and receipt together, with an
    # identical session basename. Reject swapped unrelated session logs.
    # The absent-log case still requires a real, unlinked parent. Check
    # before resolve(), which would conceal a dangling or redirected link.
    require_unlinked_path(raw_log.parent)
    if raw_log.is_symlink():
        fail("Runtime log must not be a symbolic link.")
    if raw_log.exists():
        require_unlinked_path(raw_log)
    log = raw_log.resolve(strict=False)
    current_receipt = receipt_file.resolve()
    if log.parent != current_receipt.parent or log.stem != current_receipt.stem:
        fail("Runtime log does not belong to this receipt's session directory/name.")
    if log == candidate_root or log.is_relative_to(candidate_root):
        fail("Runtime log must remain OUTSIDE the sealed candidate.")

    present = receipt["unreal_log_present"]
    digest = receipt.get("unreal_log_sha256")
    size = receipt.get("unreal_log_bytes")
    if not present:
        if digest is not None or size is not None or receipt["startup_log_markers_pass"]:
            fail("An absent runtime log cannot have a checksum, size or passing markers.")
        if log.exists() or log.is_symlink():
            fail("Receipt says runtime log was absent but a log exists now.")
        return False
    if not require_hash(digest, "Runtime log SHA256"):
        # require_hash returns the validated lowercase digest or raises.
        fail("Runtime log SHA256 missing.")
    if type(size) is not int or size < 0:
        fail("Runtime log byte length is invalid.")
    if not log.is_file():
        fail("Recorded runtime log is missing.")
    require_unlinked_path(raw_log)
    if log.stat().st_size != size or sha256(log) != require_hash(digest, "Runtime log SHA256"):
        fail("Runtime log changed after the recorded game session (size/SHA256 mismatch).")
    return True


def check_postrun_archive_receipt(receipt: dict) -> bool:
    """Schema-2 opt-in seal status; historical receipts remain unproven.

    An unsuccessful exit seal cannot be turned into valid QA evidence by
    subsequently restoring the archive or editing its stored hashes.
    """
    has_pass = "candidate_integrity_at_exit_pass" in receipt
    has_error = "candidate_integrity_at_exit_error" in receipt
    if has_pass != has_error:
        fail("Incomplete post-run archive integrity receipt fields.")
    if not has_pass:
        return False  # Legacy schema-1/2 receipts never proved an exit seal.
    if receipt["schema_version"] != 2:
        fail("Post-run archive integrity fields require a schema-2 receipt.")
    passed = receipt["candidate_integrity_at_exit_pass"]
    detail = receipt["candidate_integrity_at_exit_error"]
    if type(passed) is not bool:
        fail("Post-run archive integrity status must be a boolean.")
    if passed:
        if detail is not None:
            fail("Passing post-run archive integrity cannot contain an error.")
        return True
    if not isinstance(detail, str) or not 1 <= len(detail) <= 2000:
        fail("Failed post-run archive integrity must include a bounded error.")
    fail("Post-run candidate archive integrity was NOT preserved during this session.")


def candidate_context(receipt_file: Path) -> tuple[dict, Path, Path, Path, str]:
    receipt, receipt_hash = read_json_snapshot(receipt_file)
    if type(receipt.get("schema_version")) is not int or receipt["schema_version"] not in (1, 2) or receipt.get("status") != "UNVERIFIED_PERSONAL_RUNTIME_PROBE":
        fail("Only private Win64 runtime-probe receipts are accepted.")
    if receipt.get("gameplay_verified") is not False:
        fail("Runtime receipts must NEVER claim verified gameplay.")
    if receipt.get("source") != "locally_launched_packaged_win64_candidate":
        fail("Unrecognized candidate source.")
    if not isinstance(receipt.get("process_exit_code"), (int, type(None))) or isinstance(receipt.get("process_exit_code"), bool):
        fail("Invalid process exit code.")
    if not isinstance(receipt.get("unreal_log_present"), bool) or not isinstance(receipt.get("startup_log_markers_pass"), bool):
        fail("Runtime log status must be explicit booleans.")
    check_postrun_archive_receipt(receipt)
    raw_root, raw_exe = receipt.get("candidate_directory"), receipt.get("executable_path")
    if not isinstance(raw_root, str) or not isinstance(raw_exe, str):
        fail("Candidate and EXE paths are required.")
    # Check raw supplied paths before .resolve() can conceal a junction.
    require_unlinked_path(Path(raw_root))
    require_unlinked_path(Path(raw_exe))
    root, exe = Path(raw_root).resolve(), Path(raw_exe).resolve()
    if receipt_file.resolve().is_relative_to(root):
        fail("Runtime receipt must remain OUTSIDE the sealed candidate.")
    if not root.is_dir() or not exe.is_file() or exe.name.lower() != "latebrake.exe":
        fail("The candidate and its genuine-named EXE must exist locally.")
    if exe == root or not exe.is_relative_to(root):
        fail("EXE escapes the candidate directory.")
    manifest = root / "Latebrake-candidate-manifest.json"
    require_unlinked_path(manifest)
    if not manifest.is_file() or not manifest.is_relative_to(root):
        fail("Candidate manifest must exist within its own directory.")
    if sha256(exe) != require_hash(receipt.get("executable_sha256"), "Receipt EXE hash"):
        fail("EXE SHA256 no longer matches the runtime receipt.")
    if sha256(manifest) != require_hash(receipt.get("candidate_manifest_sha256"), "Receipt manifest hash"):
        fail("Manifest SHA256 no longer matches the runtime receipt.")
    # Do a second, read-only closed-world inspection of every cooked file,
    # not only the EXE/manifest identity. This still does not authenticate
    # Unreal compilation, game launch or manual gameplay claims.
    verify_candidate_archive(root, manifest)
    verify_runtime_log(receipt_file, receipt, root)
    if sha256(receipt_file) != receipt_hash:
        fail("Runtime receipt changed while verifying candidate evidence.")
    return receipt, root, exe, manifest, receipt_hash


def write_new(path: Path, value: dict, candidate_root: Path) -> None:
    supplied = path.absolute()
    if supplied.is_symlink():
        fail("Refusing to overwrite linked private QA evidence.")
    require_unlinked_path(supplied.parent)
    destination = supplied.resolve(strict=False)
    if destination == candidate_root or destination.is_relative_to(candidate_root):
        fail("QA notes must stay OUTSIDE the sealed game candidate directory.")
    if destination.exists():
        fail(f"Refusing to overwrite existing private QA evidence: {destination}")
    if not destination.parent.is_dir():
        fail("Create the parent QA folder explicitly before writing evidence.")
    with destination.open("x", encoding="utf-8", newline="\n") as output:
        json.dump(value, output, indent=2, ensure_ascii=False)
        output.write("\n")


def new_template(args: argparse.Namespace) -> None:
    receipt, root, _, _, receipt_hash = candidate_context(args.receipt)
    template = {
        "schema_version": SCHEMA,
        "status": "MANUAL_WIN64_QA_UNVERIFIED",
        "gameplay_verified": False,
        "receipt_sha256": receipt_hash,
        "executable_sha256": require_hash(receipt["executable_sha256"], "EXE hash"),
        "candidate_manifest_sha256": require_hash(receipt["candidate_manifest_sha256"], "Manifest hash"),
        "environment": {"windows_version": "", "cpu": "", "gpu": "", "controller": ""},
        "checks": {name: {"result": "not_tested", "notes": ""} for name in CHECKS},
        "warning": WARN,
    }
    if sha256(args.receipt) != receipt_hash:
        fail("Runtime receipt changed while constructing manual QA checklist.")
    write_new(args.output, template, root)
    print(f"Unverified manual QA checklist created: {args.output}")


def evaluate(args: argparse.Namespace) -> None:
    receipt, root, _, _, receipt_hash = candidate_context(args.receipt)
    checklist = read_json(args.checklist)
    if type(checklist.get("schema_version")) is not int or checklist["schema_version"] != SCHEMA or checklist.get("status") != "MANUAL_WIN64_QA_UNVERIFIED":
        fail("Unsupported manual QA checklist schema/status.")
    if checklist.get("gameplay_verified") is not False:
        fail("A manually edited checklist cannot assert gameplay certification.")
    if require_hash(checklist.get("receipt_sha256"), "Checklist receipt hash") != receipt_hash:
        fail("QA checklist belongs to a different runtime session.")
    for key in ("executable_sha256", "candidate_manifest_sha256"):
        if require_hash(checklist.get(key), key) != require_hash(receipt[key], key):
            fail(f"Checklist references a different game candidate: {key}")
    environment = checklist.get("environment")
    if not isinstance(environment, dict) or set(environment) != {"windows_version", "cpu", "gpu", "controller"}:
        fail("QA environment must include Windows, CPU, GPU and controller fields.")
    if any(not isinstance(v, str) or len(v) > 250 for v in environment.values()):
        fail("Environment entries must be short text.")
    checks = checklist.get("checks")
    if not isinstance(checks, dict) or set(checks) != set(CHECKS):
        fail("QA checks cannot be missing, duplicated or replaced.")
    counts = {"pass": 0, "fail": 0, "not_tested": 0}
    for name in CHECKS:
        check = checks[name]
        if not isinstance(check, dict) or set(check) != {"result", "notes"}:
            fail(f"Malformed QA check entry: {name}")
        result, notes = check["result"], check["notes"]
        if not isinstance(result, str) or result not in RESULTS:
            fail(f"Invalid manual QA result for {name}")
        if not isinstance(notes, str) or len(notes) > 2000:
            fail(f"Invalid notes for {name}")
        if result in ("pass", "fail") and len(notes.strip()) < 12:
            fail(f"Manual {result} for {name} requires a descriptive observation (at least 12 characters).")
        counts[result] += 1
    evaluation = {
        "schema_version": SCHEMA,
        "status": "SELF_REPORTED_WIN64_QA_UNVERIFIED",
        "gameplay_verified": False,
        "ready_for_release": False,
        "receipt_sha256": receipt_hash,
        "executable_sha256": receipt["executable_sha256"],
        "candidate_manifest_sha256": receipt["candidate_manifest_sha256"],
        "runtime_exit_ok": receipt["process_exit_code"] == 0,
        "runtime_log_present": receipt["unreal_log_present"],
        "runtime_log_integrity_verified": (
            receipt["schema_version"] == 2 and receipt["unreal_log_present"]
        ),
        "candidate_integrity_at_exit_verified": (
            receipt["schema_version"] == 2 and
            receipt.get("candidate_integrity_at_exit_pass") is True
        ),
        "startup_log_markers_pass": receipt["startup_log_markers_pass"],
        "manual_counts": counts,
        "all_checks_self_reported_pass": counts["pass"] == len(CHECKS),
        "environment": environment,
        "checks": checks,
        "warning": WARN,
        "next_gate": (
            "Independently re-run full candidate manifest policy, verify UE/UHT "
            "build and cook provenance, inspect installed hardware driving, "
            "and review issue #148 before publishing any playable game."
        ),
    }
    if sha256(args.receipt) != receipt_hash:
        fail("Runtime receipt changed while constructing manual QA review.")
    write_new(args.output, evaluation, root)
    print(f"Unverified self-reported QA summary created: {args.output}")
    print(f"Observed pass={counts['pass']}, fail={counts['fail']}, not_tested={counts['not_tested']}.")
    print("This never certifies a playable game or enables a release.")


def audit_race(args: argparse.Namespace) -> None:
    """Parse only the exact schema-2 runtime log sealed by this receipt.

    A successful hash comparison proves consistency between local files and
    user-editable metadata, not the origin or authenticity of any Unreal
    runtime, screenshot, player race or Win64 executable.
    """
    receipt, root, _, manifest, receipt_hash = candidate_context(args.receipt)
    if receipt["schema_version"] != 2 or receipt["unreal_log_present"] is not True:
        fail("Race audit requires a schema-2 receipt with a present, hashed runtime log.")
    raw_log = Path(receipt["unreal_log_path"])
    require_unlinked_path(raw_log)
    if raw_log.stat().st_size > MAX_LOG_BYTES:
        fail("Race audit log exceeds 32 MiB parser safety limit.")
    # Rehash the exact byte snapshot we actually parse: a diagnostic file
    # could change between candidate_context() verification and this read.
    log_bytes = raw_log.read_bytes()
    if (len(log_bytes) > MAX_LOG_BYTES or
            len(log_bytes) != receipt["unreal_log_bytes"] or
            hashlib.sha256(log_bytes).hexdigest() != require_hash(
                receipt["unreal_log_sha256"], "Runtime log hash"
            )):
        fail("Runtime log changed while constructing race audit report.")
    try:
        events = analyze_race_audit(
            log_bytes.decode("utf-8-sig"),
            require_finish=args.require_finish,
        )
    except RaceAuditError as error:
        fail(f"Race audit rejected: {error}")
    # candidate_context() has already independently rehashed the complete
    # closed-world UAT archive. The manifest is also pinned to this receipt
    # and its schema/provenance fields were validated by that same call.
    manifest_bytes = manifest.read_bytes()
    if hashlib.sha256(manifest_bytes).hexdigest() != require_hash(
        receipt["candidate_manifest_sha256"], "Manifest hash"
    ):
        fail("Manifest changed while constructing race audit report.")
    metadata = json.loads(
        manifest_bytes.decode("utf-8-sig"),
        object_pairs_hook=unique_pairs,
    )
    report = {
        "schema_version": 1,
        "status": "HASH_BOUND_SOURCE_RACE_AUDIT_UNVERIFIED",
        "source_authenticity_verified": False,
        "gameplay_verified": False,
        "ready_for_release": False,
        "receipt_sha256": receipt_hash,
        "executable_sha256": require_hash(receipt["executable_sha256"], "EXE hash"),
        "candidate_manifest_sha256": require_hash(
            receipt["candidate_manifest_sha256"], "Manifest hash"
        ),
        "runtime_log_sha256": require_hash(
            receipt["unreal_log_sha256"], "Runtime log hash"
        ),
        "source_commit": metadata["source_commit"].lower(),
        "unreal_engine_build_sha256": require_hash(
            metadata["unreal_engine_build_sha256"], "Engine build hash"
        ),
        "starter_map_sha256": require_hash(
            metadata["starter_map_sha256"], "Circuit map hash"
        ),
        "candidate_file_count": len(metadata["files"]),
        "runtime_log_integrity_verified": True,
        "candidate_integrity_at_exit_verified": (
            receipt.get("candidate_integrity_at_exit_pass") is True
        ),
        "runtime_exit_ok": receipt["process_exit_code"] == 0,
        "startup_log_markers_pass": receipt["startup_log_markers_pass"],
        "race_audit": events,
        "warning": WARN,
        "next_gate": (
            "Compare against observed gameplay and original Windows runtime logs; "
            "qualify installed Unreal 5.8, cooked track, physical gates, "
            "controls, saves and hardware under issue #148."
        ),
    }
    if sha256(args.receipt) != receipt_hash:
        fail("Runtime receipt changed while constructing race audit report.")
    write_new(args.output, report, root)
    print(f"Unverified hash-bound race audit created: {args.output}")
    print(
        f"Attempt records={events['attempt_count']}, accepted gates="
        f"{events['accepted_gate_events']}, "
        f"reported finishes={events['reported_finished_attempts']}."
    )
    print("A hash-consistent, editable runtime log never certifies actual gameplay.")


def garage_context(args: argparse.Namespace) -> tuple[dict, Path, dict]:
    """Require a modern sealed runtime session at the operator-reviewed SHA."""
    expected = garage.checked_source_sha(args.expected_source)
    receipt_file = args.receipt.absolute()
    require_unlinked_path(receipt_file)
    before = sha256(receipt_file)
    receipt, root, _, manifest, receipt_hash = candidate_context(receipt_file)
    if before != receipt_hash:
        fail("Runtime receipt changed during verification.")
    if (receipt["schema_version"] != 2 or
            receipt["unreal_log_present"] is not True or
            receipt.get("candidate_integrity_at_exit_pass") is not True):
        fail("Garage review requires a schema-2 receipt, sealed log and preserved exit archive.")
    if manifest.stat().st_size > MAX_MANIFEST_BYTES:
        fail("Candidate manifest exceeds the integrity parser limit.")
    raw = manifest.read_bytes()
    if (len(raw) > MAX_MANIFEST_BYTES or hashlib.sha256(raw).hexdigest() !=
            require_hash(receipt["candidate_manifest_sha256"], "Manifest hash")):
        fail("Manifest changed during Garage review.")
    metadata = json.loads(raw.decode("utf-8-sig"), object_pairs_hook=unique_pairs)
    if garage.checked_source_sha(metadata.get("source_commit")) != expected:
        fail("Candidate source commit differs from the exact reviewed SHA.")
    identity = {
        "source_commit": expected,
        "receipt_sha256": receipt_hash,
        "executable_sha256": require_hash(receipt["executable_sha256"], "EXE hash"),
        "candidate_manifest_sha256": require_hash(receipt["candidate_manifest_sha256"], "Manifest hash"),
        "runtime_log_sha256": require_hash(receipt["unreal_log_sha256"], "Runtime log hash"),
        "unreal_engine_build_sha256": require_hash(metadata["unreal_engine_build_sha256"], "Engine hash"),
        "starter_map_sha256": require_hash(metadata["starter_map_sha256"], "Map hash"),
    }
    return receipt, root, identity


def garage_template(args: argparse.Namespace) -> None:
    _, root, identity = garage_context(args)
    template = {
        "schema_version": garage.SCHEMA,
        "status": garage.STATUS,
        "gameplay_verified": False,
        "ready_for_release": False,
        "identity": identity,
        "environment": garage.empty_environment(),
        "checks": garage.empty_checks(),
        "warning": garage.WARNING,
    }
    if sha256(args.receipt) != identity["receipt_sha256"]:
        fail("Runtime receipt changed before writing Garage checklist.")
    require_unlinked_path(args.output.absolute().parent)
    write_new(args.output, template, root)
    print(f"Unverified Garage checklist created: {args.output}")
    print(f"Manual scenarios: {len(template['checks'])}. No scenario is pre-passed.")


def garage_read_checklist(args: argparse.Namespace, identity: dict) -> dict:
    require_unlinked_path(args.checklist.absolute())
    checklist = read_json(args.checklist)
    if (type(checklist.get("schema_version")) is not int or
            checklist["schema_version"] != garage.SCHEMA or
            checklist.get("status") != garage.STATUS or
            checklist.get("gameplay_verified") is not False or
            checklist.get("ready_for_release") is not False):
        fail("Garage checklist schema/status cannot certify gameplay or release.")
    if checklist.get("identity") != identity:
        fail("Garage checklist belongs to a different source or runtime session.")
    garage.evaluate_observations(checklist.get("environment"), checklist.get("checks"))
    return checklist


def garage_evaluate(args: argparse.Namespace) -> None:
    receipt, root, identity = garage_context(args)
    checklist = garage_read_checklist(args, identity)
    observations = garage.evaluate_observations(checklist["environment"], checklist["checks"])
    blockers = []
    if receipt["process_exit_code"] != 0:
        blockers.append("runtime_exit_not_zero")
    if receipt["startup_log_markers_pass"] is not True:
        blockers.append("startup_markers_not_passing")
    if not observations["environment_complete"]:
        blockers.append("environment_incomplete")
    if observations["unresolved_scenarios"]:
        blockers.append("manual_observations_incomplete_or_failed")
    summary = {
        "schema_version": garage.SCHEMA,
        "status": garage.SUMMARY_STATUS,
        "source_authenticity_verified": False,
        "gameplay_verified": False,
        "ready_for_release": False,
        "identity": identity,
        "manual_observations": observations,
        "runtime_exit_ok": receipt["process_exit_code"] == 0,
        "startup_log_markers_pass": receipt["startup_log_markers_pass"],
        "candidate_integrity_at_exit_verified": True,
        "runtime_log_integrity_verified": True,
        "blocking_observations": blockers,
        "warning": garage.WARNING,
    }
    if sha256(args.receipt) != identity["receipt_sha256"]:
        fail("Runtime receipt changed before writing Garage summary.")
    require_unlinked_path(args.output.absolute().parent)
    write_new(args.output, summary, root)
    print(f"Unverified Garage summary created: {args.output}")
    print("Manual results: " + str(observations["counts"]))
    print("No automated merge or release authorization.")


def garage_aggregate(args: argparse.Namespace) -> None:
    if not 1 <= len(args.session) <= garage.MAX_SESSIONS:
        fail("Garage aggregation requires one to sixteen receipt/checklist pairs.")
    sessions = []
    source_identity = None
    roots = []
    diagnostics = []
    for receipt_path, checklist_path in args.session:
        session_args = argparse.Namespace(receipt=Path(receipt_path),
            checklist=Path(checklist_path), expected_source=args.expected_source)
        receipt, root, identity = garage_context(session_args)
        checklist = garage_read_checklist(session_args, identity)
        # Session receipts differ; all actual build identities must agree.
        build = {key: value for key, value in identity.items()
                 if key not in ("receipt_sha256", "runtime_log_sha256")}
        if source_identity is None:
            source_identity = build
        elif source_identity != build:
            fail("Cannot combine Garage observations from different build identities.")
        roots.append(root)
        sessions.append(checklist)
        diagnostics.append({
            "receipt_sha256": identity["receipt_sha256"],
            "runtime_log_sha256": identity["runtime_log_sha256"],
            "runtime_exit_ok": receipt["process_exit_code"] == 0,
            "startup_log_markers_pass": receipt["startup_log_markers_pass"],
            "environment_complete": all(value.strip() for value in checklist["environment"].values()),
        })
        if sha256(session_args.receipt) != identity["receipt_sha256"]:
            fail("Runtime receipt changed during Garage aggregation.")
    observations = garage.merge_session_observations(sessions)
    blockers = []
    if any(not d["runtime_exit_ok"] for d in diagnostics):
        blockers.append("runtime_exit_not_zero")
    if any(not d["startup_log_markers_pass"] for d in diagnostics):
        blockers.append("startup_markers_not_passing")
    if any(not d["environment_complete"] for d in diagnostics):
        blockers.append("environment_incomplete")
    if observations["unresolved_scenarios"]:
        blockers.append("manual_observations_incomplete_or_failed")
    if observations["conflicting_scenarios"]:
        blockers.append("conflicting_manual_observations")
    destination = args.output.resolve(strict=False)
    if any(destination == root or destination.is_relative_to(root) for root in roots):
        fail("Aggregate must stay OUTSIDE every sealed game candidate.")
    require_unlinked_path(args.output.absolute().parent)
    summary = {
        "schema_version": garage.SCHEMA,
        "status": "MULTI_SESSION_NATIVE_GARAGE_OBSERVATIONS_UNVERIFIED",
        "source_authenticity_verified": False,
        "gameplay_verified": False,
        "ready_for_release": False,
        "build_identity": source_identity,
        "sessions": diagnostics,
        "manual_observations": observations,
        "blocking_observations": blockers,
        "warning": garage.WARNING,
    }
    write_new(args.output, summary, roots[0])
    print(f"Unverified aggregate Garage observations: {args.output}")
    print(f"Sessions={len(sessions)}; conflicting scenarios={len(observations['conflicting_scenarios'])}.")
    print("Prior failures are preserved. No automated merge or release authorization.")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    for command in ("init", "evaluate", "audit", "garage-init", "garage-evaluate"):
        step = commands.add_parser(command)
        step.add_argument("--receipt", type=Path, required=True, help="Private JSON receipt from Run-WindowsPlaytest.ps1")
        step.add_argument("--output", type=Path, required=True, help="New JSON path outside the candidate game")
        if command in ("evaluate", "garage-evaluate"):
            step.add_argument("--checklist", type=Path, required=True, help="Edited private manual test checklist")
        if command.startswith("garage-"):
            step.add_argument("--expected-source", required=True, help="Exact reviewed 40-character source SHA")
        if command == "audit":
            step.add_argument(
                "--require-finish", action="store_true",
                help="Reject records without a complete reported ordered race finish",
            )
    aggregate = commands.add_parser("garage-aggregate")
    aggregate.add_argument("--expected-source", required=True)
    aggregate.add_argument("--session", nargs=2, action="append", required=True,
                           metavar=("RECEIPT", "CHECKLIST"))
    aggregate.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        {"init": new_template, "evaluate": evaluate, "audit": audit_race,
         "garage-init": garage_template, "garage-evaluate": garage_evaluate,
         "garage-aggregate": garage_aggregate}[args.command](args)
        return 0
    except (ValueError, OSError, TypeError, KeyError) as error:
        print(f"Private Win64 QA review rejected: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
