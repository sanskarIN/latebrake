# LateBrake Replay Studio — Offline browser source review

**This is a developer-facing, offline, six-car analysis utility, not a playable game.**
The tool consumes existing Replay Studio v2 `.lbrs` files and never sends
recordings to the network, authenticates a driver, changes game state, awards
credits, identifies official winners, or qualifies Unreal Engine gameplay.

It is a sibling to the portable C++ Replay Studio already introduced in draft
PR #483 and must be integrated on top of its exact head, not on the old
`main` release. The browser bundle is independent of Node at runtime and does
not load CDNs, webfonts, service workers, remote APIs, or cloud storage.

## Local build

Requirements: Node.js 22+, npm and TypeScript 5.8 or later.

```bash
cd Tools/ReplayStudioWeb
npm install --ignore-scripts
npm run check
npm run build
npm run test
npm run verify
python3 -m http.server 8765 --directory dist
```

Open `http://127.0.0.1:8765` in a supported desktop browser. The web server
only serves static local files. The page's CSP disables any network connections,
including requests to the local server after page load. A direct `file:` URL
is not supported because module import policy varies by browser. Browsers are
not guaranteed to permit downloads in all private browsing modes.

Optional UI smoke testing, requiring an installed Chromium binary and the
Playwright Python package:

```bash
python3 scripts/browser-smoke.py
```

The smoke harness uses `set_content` with a self-contained test-only bundle
because some isolated runners prohibit navigation. The harness removes CSP
**only inside the disposable test page** to allow injection; the distributable
HTML always retains its fail-closed CSP.

## Workflows

Import an existing local `.lbrs` v2 recording. Only valid six-car source
observations with monotonic source clock, distinct actor identity, finite
physical values, bounded source gaps, legal movement and CRC32 are accepted.
An imported recording never gains game-engine authenticity.

After import, review the timeline, map, recorded XY paths, telemetry channels,
quality warnings, advisory events, all 15 traffic pairings, captured road
confidence, aggregate route segments, normalized sampled path pace, input
patterns, and correlated review triage. Add source-linked human notes and clips,
review source coverage, or mark human QA checklist items. Nothing can qualify a
native Unreal build through the browser alone.

The session shelf holds a fixed number of in-memory recordings. It will not
silently discard an active session; if the shelf is full it asks before
replacing the oldest retained source. Review projects contain only notes,
clips and human checklist observations, never original raw frames. A review
project may only be imported back into the identical archive identity.

Every export requires explicit consent. Optional private exports identify
whether they include raw actor IDs, source times and world coordinates;
ordinary summaries omit those fields. Unsafe filename traversal, unsupported
formats and oversized files are rejected. The command-line adapter uses
exclusive creation (`wx`) so existing destination files cannot be overwritten.

## Offline command-line interface

After `npm run build`:

```bash
node scripts/replay-cli.mjs inspect recording.lbrs
node scripts/replay-cli.mjs quality recording.lbrs
node scripts/replay-cli.mjs traffic recording.lbrs --slot 2
node scripts/replay-cli.mjs route recording.lbrs --slot 0
node scripts/replay-cli.mjs pace recording.lbrs --slot 0
node scripts/replay-cli.mjs capture recording.lbrs --slot 0
node scripts/replay-cli.mjs triage recording.lbrs --slot 0
node scripts/replay-cli.mjs practice recording.lbrs --slot 0
node scripts/replay-cli.mjs audit recording.lbrs
node scripts/replay-cli.mjs compare recording.lbrs --secondary other.lbrs
node scripts/replay-cli.mjs html recording.lbrs --consent --out review.html
node scripts/replay-cli.mjs telemetry recording.lbrs --consent --out telemetry.json
```

All calculations are evidence-only. Review triage correlates steering, braking,
nearby observed positions and gaps; it cannot determine actual collisions,
official penalties, track boundaries, physical wheel friction or race ranking.
The capture inspector reports *sampled source intervals*, never actual GPU
frame time or verified engine FPS.

## Source contract and testing

`.lbrs` v2 uses magic `LBRSTUD2`, little-endian binary fields, six actor samples,
97 bytes per car, 622 bytes per frame, 24-byte header, CRC32 trailer and 480
retained frames maximum. Do not add serialization fields or relax limits
without corresponding changes in the actual C++ owner and synchronized tests.

The GitHub workflow checks the TypeScript native contract against the real
`Source/Latebrake/Public/ReplayStudio/ReplayStudioArchive.h` and
`ReplayStudioTypes.h`, builds on Ubuntu/Windows/macOS, runs the unit,
contract and CLI integration suites and executes no GitHub writes.

Manual acceptance still requires a real UE 5.8/UHT build, a physical six-car
race through the official life cycle, freeze/restart verification, installed
Windows gameplay and source-identity review. These cannot be substituted by
passing browser tests or local C++ mock builds.

## Development boundaries

- No source archives, temporary fixtures, `dist/`, dependency packages or
  generated binary assets should be committed.
- No remote network activity is required or authorized by this utility.
- Imported source observations are never trusted as authority for gameplay.
- Native Unreal source is read only by build-time verification; nothing here
  modifies the game, release tags, user progression or saved results.
- Review files and report exports are local human choices; they do not certify
  hardware, gameplay behavior, published assets or the official release.
