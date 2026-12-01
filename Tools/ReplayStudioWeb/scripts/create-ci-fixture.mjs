#!/usr/bin/env node
/** A deterministic, generated archive validates the standalone CLI end-to-end. */
import {writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {encodeFixture,makeFrames} from '../dist/tests/fixtures.js';
const destination=process.argv[2]??join(tmpdir(),'latebrake-replay-cli-smoke.lbrs');
const bytes=encodeFixture(makeFrames(80));
await writeFile(destination,bytes,{flag:'wx',mode:0o600});
console.log(`Offline fixture created (${bytes.length} bytes), source-only: ${destination}`);
