/**
 * Browser-side representation of the portable Replay Studio v2 archive.
 * This is intentionally NOT a game-state model: it cannot authorize physics,
 * lap results, official gate credits, awards, or progression.
 */
export const CAR_COUNT = 6;
export const MAX_FRAMES = 480;
export const HEADER_BYTES = 24;
export const CAR_BYTES = 8 + 11 * 8 + 1;
export const FRAME_BYTES = 3 * 8 + 2 * 8 + CAR_COUNT * CAR_BYTES;
export const MAX_ARCHIVE_BYTES = HEADER_BYTES + MAX_FRAMES * FRAME_BYTES + 4;
export const ARCHIVE_VERSION = 2;
export const ARCHIVE_MAGIC = 'LBRSTUD2';
export const MAX_SECONDS = 86400;
export const MAX_DELTA = 0.1;
export const EPS = 1e-8;
export const MAX_POS = 1_000_000;
export const MAX_SPEED = 15_000;
export const POSITION_MARGIN = 175;
export const COLORS = ['#34D399','#60A5FA','#FBBF24','#F472B6','#A78BFA','#FB7185'] as const;
export type Slot = 0 | 1 | 2 | 3 | 4 | 5;
export interface Vec3 { readonly x: number; readonly y: number; readonly z: number; }
export interface CarSample {
  readonly actor: bigint;
  readonly position: Vec3;
  readonly velocity: Vec3;
  readonly heading: number;
  readonly steering: number;
  readonly throttle: number;
  readonly brake: number;
  readonly roadConfidence: number;
  readonly physicalBodyObserved: true;
  readonly roadContactObserved: true;
  readonly engineClockRunning: true;
}
export type CarRoster = readonly [CarSample,CarSample,CarSample,CarSample,CarSample,CarSample];
export interface Frame {
  readonly attempt: bigint;
  readonly revision: bigint;
  readonly sourceFrame: bigint;
  readonly activeSeconds: number;
  readonly deltaSeconds: number;
  readonly cars: CarRoster;
  readonly allSixActorsObserved: true;
  readonly sourceOnly: true;
}
export interface Header { readonly version: 2; readonly declaredFrames: number; readonly flags: 1; readonly reserved: 0; }
export interface Archive {
  readonly header: Header;
  readonly frames: readonly Frame[];
  readonly checksum: number;
  readonly sizeBytes: number;
  readonly identity: string;
  readonly imported: true;
  readonly authoritative: false;
}
export type ParseStage = 'size' | 'magic' | 'header' | 'checksum' | 'frame' |
  'transition' | 'complete';
export type RejectReason = 'too-small' | 'too-large' | 'bad-magic' | 'version' |
  'flags' | 'reserved' | 'frame-count' | 'length' | 'checksum' | 'truncated' |
  'invalid-frame' | 'invalid-chassis' | 'duplicate-actor' | 'attempt' |
  'revision' | 'roster' | 'source-rollback' | 'source-gap' | 'clock' |
  'impossible-motion' | 'resource-limit';
export class ArchiveError extends Error {
  override readonly name = 'ArchiveError';
  constructor(readonly stage: ParseStage, readonly reason: RejectReason,
    readonly offset: number, readonly frameIndex: number | null = null) {
    super(`Replay archive ${reason} at ${stage} (offset ${offset}` +
      (frameIndex === null ? ')' : `, frame ${frameIndex})`));
  }
}
export interface Observation {
  readonly seconds: number;
  readonly sourceA: bigint;
  readonly sourceB: bigint;
  readonly fraction: number;
  readonly cars: CarRoster;
  readonly authenticated: false;
  readonly collisionEvaluated: false;
}
export interface AnalysisRange { readonly from: number; readonly to: number; }
export interface TimeWindow {
  readonly start: number;
  readonly end: number;
}
export interface Point2 { readonly x: number; readonly y: number; }
export interface Rect { readonly x: number; readonly y: number; readonly width: number; readonly height: number; }
export interface ReportProvenance {
  readonly format: 'latebrake-replay-web-review';
  readonly version: 1;
  readonly sourceOnly: true;
  readonly official: false;
  readonly imported: true;
  readonly checksum: string;
}
export function finite(value: number): boolean { return Number.isFinite(value); }
export function clamp(value: number, low: number, high: number): number {
  return Math.max(low, Math.min(high, value));
}
export function clamp01(value: number): number { return clamp(value,0,1); }
export function distance2(a: Point2,b: Point2): number { return Math.hypot(a.x-b.x,a.y-b.y); }
export function distance3(a: Vec3,b: Vec3): number { return Math.hypot(a.x-b.x,a.y-b.y,a.z-b.z); }
export function length3(a: Vec3): number { return Math.hypot(a.x,a.y,a.z); }
export function dot3(a: Vec3,b: Vec3): number { return a.x*b.x+a.y*b.y+a.z*b.z; }
export function interpolateNumber(a: number,b: number,t: number): number { return a+(b-a)*t; }
export function interpolatePoint(a: Vec3,b: Vec3,t: number): Vec3 {
  return {x:interpolateNumber(a.x,b.x,t), y:interpolateNumber(a.y,b.y,t),
    z:interpolateNumber(a.z,b.z,t)};
}
export function wrapAngle(value: number): number {
  const period = 2 * Math.PI;
  const normalized = ((value + Math.PI) % period + period) % period - Math.PI;
  return normalized === -Math.PI && value > 0 ? Math.PI : normalized;
}
export function interpolateHeading(a: number,b: number,t: number): number {
  return wrapAngle(a + wrapAngle(b-a)*t);
}
export function speedKmh(car: CarSample): number { return length3(car.velocity)*0.036; }
export function validSlot(slot: number): slot is Slot {
  return Number.isInteger(slot) && slot>=0 && slot<CAR_COUNT;
}
export function validRange(range: AnalysisRange,size: number): boolean {
  return Number.isInteger(range.from) && Number.isInteger(range.to) &&
    range.from>=0 && range.to<=size && range.to>range.from;
}
export function boundedPoint(p: Vec3,maximum: number): boolean {
  return finite(p.x) && finite(p.y) && finite(p.z) &&
    Math.abs(p.x)<=maximum && Math.abs(p.y)<=maximum && Math.abs(p.z)<=maximum;
}
export function validCar(car: CarSample): boolean {
  return car.actor>0n && car.physicalBodyObserved && car.roadContactObserved &&
    car.engineClockRunning && boundedPoint(car.position,MAX_POS) &&
    boundedPoint(car.velocity,MAX_SPEED) && finite(car.heading) &&
    Math.abs(car.heading)<=1000 && finite(car.steering) &&
    Math.abs(car.steering)<=1 && finite(car.throttle) && car.throttle>=0 &&
    car.throttle<=1 && finite(car.brake) && car.brake>=0 && car.brake<=1 &&
    finite(car.roadConfidence) && car.roadConfidence>=0.8 &&
    car.roadConfidence<=1 && length3(car.velocity)<=MAX_SPEED;
}
export function validFrame(frame: Frame): RejectReason | null {
  if(frame.attempt===0n || frame.revision===0n || frame.sourceFrame===0n ||
    !frame.allSixActorsObserved || !frame.sourceOnly ||
    !finite(frame.activeSeconds) || frame.activeSeconds<=0 ||
    frame.activeSeconds>MAX_SECONDS || !finite(frame.deltaSeconds) ||
    frame.deltaSeconds<=0 || frame.deltaSeconds>MAX_DELTA+EPS ||
    frame.deltaSeconds>frame.activeSeconds+EPS || frame.cars.length!==CAR_COUNT)
    return 'invalid-frame';
  const actors = new Set<bigint>();
  for(const car of frame.cars) {
    if(!validCar(car)) return 'invalid-chassis';
    if(actors.has(car.actor)) return 'duplicate-actor';
    actors.add(car.actor);
  }
  return null;
}
export function validTransition(a: Frame,b: Frame): RejectReason | null {
  if(a.attempt!==b.attempt) return 'attempt';
  if(a.revision!==b.revision) return 'revision';
  for(let i=0;i<CAR_COUNT;i++) if(a.cars[i].actor!==b.cars[i].actor) return 'roster';
  if(b.sourceFrame<=a.sourceFrame) return 'source-rollback';
  if(b.sourceFrame-a.sourceFrame>8n) return 'source-gap';
  const dt=b.activeSeconds-a.activeSeconds;
  if(!finite(dt) || dt<=EPS || dt>MAX_DELTA+EPS ||
    Math.abs(dt-b.deltaSeconds)>0.02+EPS) return 'clock';
  for(let i=0;i<CAR_COUNT;i++) {
    const x=a.cars[i],y=b.cars[i];
    const moved=distance3(x.position,y.position);
    const limit=dt*Math.max(length3(x.velocity),length3(y.velocity))+POSITION_MARGIN;
    if(!finite(moved) || !finite(limit) || moved>limit+EPS) return 'impossible-motion';
  }
  return null;
}
export function secondsLabel(seconds: number): string {
  if(!finite(seconds) || seconds<0) return '—';
  const m=Math.floor(seconds/60), s=seconds-m*60;
  return `${String(m).padStart(2,'0')}:${s.toFixed(2).padStart(5,'0')}`;
}
export function numberLabel(number: number,precision=1): string {
  return finite(number)?number.toFixed(precision):'—';
}
export function safeU64Label(value: bigint): string { return value.toString(10); }
export function checksumLabel(value: number): string {
  return (value>>>0).toString(16).padStart(8,'0');
}
