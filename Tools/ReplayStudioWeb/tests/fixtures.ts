import {ARCHIVE_MAGIC,ARCHIVE_VERSION,CAR_COUNT,FRAME_BYTES,HEADER_BYTES,
  type Archive,type Frame,type CarSample,type CarRoster, type Vec3} from '../src/domain.js';
import {crc32} from '../src/crc32.js';
import {parseArchive} from '../src/binary.js';
/** Canonical, engine-independent test writer; deliberately not shipped into the UI bundle. */
export function makeFrame(index:number,options:{
  attempt?:bigint;revision?:bigint;time?:number;delta?:number;
  xBase?:number;speed?:number;brake?:number;steering?:number;
  road?:number;actorBase?:bigint
}={}):Frame {
  const seconds=options.time??index*0.05;
  const cars:Array<CarSample>=[];
  for(let slot=0;slot<CAR_COUNT;slot++) {
    const position:Vec3={x:(options.xBase??0)+index*5,y:slot*400,z:0};
    const velocity:Vec3={x:options.speed??100,y:0,z:0};
    cars.push({actor:(options.actorBase??100n)+BigInt(slot),position,velocity,
      heading:0,steering:options.steering??0,throttle:0.5,brake:options.brake??0,
      roadConfidence:options.road??1,physicalBodyObserved:true,
      roadContactObserved:true,engineClockRunning:true});
  }
  return {attempt:options.attempt??17n,revision:options.revision??3n,
    sourceFrame:BigInt(index),activeSeconds:seconds,deltaSeconds:options.delta??0.05,
    cars:cars as unknown as CarRoster,allSixActorsObserved:true,sourceOnly:true};
}
export function makeFrames(count:number,begin=1):Frame[] {
  return Array.from({length:count},(_,i)=>makeFrame(i+begin));
}
class Writer {
  readonly bytes:Uint8Array;
  private readonly view:DataView;
  offset=0;
  constructor(size:number){this.bytes=new Uint8Array(size);this.view=new DataView(this.bytes.buffer);}
  u8(value:number):void{this.view.setUint8(this.offset,value);this.offset++;}
  u32(value:number):void{this.view.setUint32(this.offset,value,true);this.offset+=4;}
  u64(value:bigint):void{this.view.setBigUint64(this.offset,value,true);this.offset+=8;}
  f64(value:number):void{this.view.setFloat64(this.offset,value,true);this.offset+=8;}
  vec3(p:Vec3):void{this.f64(p.x);this.f64(p.y);this.f64(p.z);}
  car(car:CarSample):void{
    this.u64(car.actor);this.vec3(car.position);this.vec3(car.velocity);
    this.f64(car.heading);this.f64(car.steering);this.f64(car.throttle);
    this.f64(car.brake);this.f64(car.roadConfidence);this.u8(7);
  }
  frame(frame:Frame):void{
    this.u64(frame.attempt);this.u64(frame.revision);this.u64(frame.sourceFrame);
    this.f64(frame.activeSeconds);this.f64(frame.deltaSeconds);
    for(const car of frame.cars)this.car(car);
  }
}
export function encodeFixture(frames:readonly Frame[]):Uint8Array {
  const w=new Writer(HEADER_BYTES+frames.length*FRAME_BYTES+4);
  for(const c of ARCHIVE_MAGIC)w.u8(c.charCodeAt(0));
  w.u32(ARCHIVE_VERSION);w.u32(frames.length);w.u32(1);w.u32(0);
  for(const frame of frames)w.frame(frame);
  const checksum=crc32(w.bytes,0,w.offset);w.u32(checksum);
  if(w.offset!==w.bytes.length)throw new Error('Fixture layout mismatch');
  return w.bytes;
}
export function fixtureArchive(count=40):Archive {return parseArchive(encodeFixture(makeFrames(count)));}
export function corruptAndReseal(bytes:Uint8Array,offset:number,value:number):Uint8Array {
  const changed=new Uint8Array(bytes);changed[offset]=value;
  const checksum=crc32(changed,0,changed.length-4);
  new DataView(changed.buffer).setUint32(changed.length-4,checksum,true);
  return changed;
}
