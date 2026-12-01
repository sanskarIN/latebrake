import {ARCHIVE_MAGIC,ARCHIVE_VERSION,CAR_BYTES,CAR_COUNT,FRAME_BYTES,HEADER_BYTES,
  MAX_ARCHIVE_BYTES,MAX_FRAMES,ArchiveError, type Archive,type CarRoster,
  type Frame,type CarSample,checksumLabel,validFrame,validTransition} from './domain.js';
import {crc32} from './crc32.js';

/** Reads only a user-selected local ArrayBuffer. No fetch, upload, or persistence. */
export class BinaryCursor {
  private readonly view: DataView;
  private pointer=0;
  constructor(readonly bytes:Uint8Array) {
    this.view=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength);
  }
  get offset():number {return this.pointer;}
  get remaining():number {return this.bytes.byteLength-this.pointer;}
  at(offset:number):void {
    if(!Number.isSafeInteger(offset)||offset<0||offset>this.bytes.byteLength)
      throw new RangeError('Invalid binary cursor offset');
    this.pointer=offset;
  }
  take(size:number):Uint8Array {
    if(!Number.isSafeInteger(size)||size<0||size>this.remaining)
      throw new RangeError('Insufficient bytes');
    const previous=this.pointer;this.pointer+=size;
    return this.bytes.subarray(previous,this.pointer);
  }
  u8():number { if(this.remaining<1)throw new RangeError('Truncated byte');return this.view.getUint8(this.pointer++);}
  u32():number {
    if(this.remaining<4)throw new RangeError('Truncated u32');
    const value=this.view.getUint32(this.pointer,true);this.pointer+=4;return value;
  }
  u64():bigint {
    if(this.remaining<8)throw new RangeError('Truncated u64');
    const value=this.view.getBigUint64(this.pointer,true);this.pointer+=8;return value;
  }
  f64():number {
    if(this.remaining<8)throw new RangeError('Truncated f64');
    const value=this.view.getFloat64(this.pointer,true);this.pointer+=8;return value;
  }
}
export interface ParseOptions {
  /** A caller may reduce the limit but never raise the canonical fixed archive cap. */
  readonly maxFrames?:number;
  readonly abort?:AbortSignal;
  readonly onProgress?:(completed:number,total:number)=>void;
}
function readCar(input:BinaryCursor):CarSample {
  const actor=input.u64();
  const position={x:input.f64(),y:input.f64(),z:input.f64()};
  const velocity={x:input.f64(),y:input.f64(),z:input.f64()};
  const heading=input.f64(),steering=input.f64(),throttle=input.f64(),brake=input.f64();
  const roadConfidence=input.f64(),flags=input.u8();
  if(flags!==7)throw new RangeError('Invalid physical observation flags');
  return {actor,position,velocity,heading,steering,throttle,brake,roadConfidence,
    physicalBodyObserved:true,roadContactObserved:true,engineClockRunning:true};
}
function readFrame(input:BinaryCursor):Frame {
  const attempt=input.u64(),revision=input.u64(),sourceFrame=input.u64();
  const activeSeconds=input.f64(),deltaSeconds=input.f64();
  const cars:Array<CarSample>=[];
  for(let i=0;i<CAR_COUNT;i++)cars.push(readCar(input));
  return {attempt,revision,sourceFrame,activeSeconds,deltaSeconds,
    cars:cars as unknown as CarRoster,allSixActorsObserved:true,sourceOnly:true};
}
export function parseArchive(buffer:Uint8Array|ArrayBuffer,options:ParseOptions={}):Archive {
  const inputBytes=buffer instanceof Uint8Array?buffer:new Uint8Array(buffer);
  if(inputBytes.length<HEADER_BYTES+4)
    throw new ArchiveError('size','too-small',inputBytes.length);
  if(inputBytes.length>MAX_ARCHIVE_BYTES)
    throw new ArchiveError('size','too-large',inputBytes.length);
  // Validate and decode the same privately owned snapshot. Without this copy,
  // an onProgress callback could mutate unread caller bytes after CRC succeeds
  // and produce an archive whose frames do not match its verified checksum.
  // The fixed size checks above happen before allocating this copy.
  const bytes=new Uint8Array(inputBytes);
  for(let i=0;i<ARCHIVE_MAGIC.length;i++)
    if(bytes[i]!==ARCHIVE_MAGIC.charCodeAt(i))throw new ArchiveError('magic','bad-magic',i);
  const input=new BinaryCursor(bytes);
  input.at(8);
  const version=input.u32(),count=input.u32(),flags=input.u32(),reserved=input.u32();
  if(version!==ARCHIVE_VERSION)throw new ArchiveError('header','version',8);
  if(flags!==1)throw new ArchiveError('header','flags',16);
  if(reserved!==0)throw new ArchiveError('header','reserved',20);
  if(options.maxFrames!==undefined&&
     (!Number.isSafeInteger(options.maxFrames)||options.maxFrames<2))
    throw new ArchiveError('header','frame-count',12);
  const max=Math.min(MAX_FRAMES,options.maxFrames??MAX_FRAMES);
  if(!Number.isSafeInteger(max)||max<2||count<2||count>max)
    throw new ArchiveError('header','frame-count',12);
  const exactSize=HEADER_BYTES+count*FRAME_BYTES+4;
  if(bytes.length!==exactSize)throw new ArchiveError('header','length',12);
  const expected=new DataView(bytes.buffer,bytes.byteOffset+bytes.length-4,4).getUint32(0,true);
  const actual=crc32(bytes,0,bytes.length-4);
  if(expected!==actual)throw new ArchiveError('checksum','checksum',bytes.length-4);
  const frames:Array<Frame>=[];
  let prev:Frame|null=null;
  for(let index=0;index<count;index++) {
    if(options.abort?.aborted)throw new DOMException('Archive loading cancelled','AbortError');
    const start=input.offset;
    let frame:Frame;
    try {frame=readFrame(input);}catch(e) {
      if(!(e instanceof RangeError))throw e;
      throw new ArchiveError('frame','truncated',start,index);
    }
    if(input.offset-start!==FRAME_BYTES)throw new ArchiveError('frame','length',start,index);
    const bad=validFrame(frame);
    if(bad)throw new ArchiveError('frame',bad,start,index);
    if(prev) {
      const transition=validTransition(prev,frame);
      if(transition)throw new ArchiveError('transition',transition,start,index);
    }
    frames.push(frame);prev=frame;
    if(index===count-1||index%32===31)options.onProgress?.(index+1,count);
  }
  if(input.offset!==bytes.length-4)throw new ArchiveError('complete','length',input.offset);
  return {
    header:{version:2,declaredFrames:count,flags:1,reserved:0},
    frames,checksum:expected,sizeBytes:bytes.length,
    identity:`${checksumLabel(expected)}-${count}-${frames[0].sourceFrame}-${frames[count-1].sourceFrame}`,
    imported:true,authoritative:false
  };
}
export interface ArchivePreview {
  readonly count:number;readonly bytes:number;readonly crc:string;
  readonly durationSeconds:number;readonly attempt:string;readonly revision:string;
  readonly roster:readonly string[];readonly firstFrame:string;readonly lastFrame:string;
}
export function previewArchive(archive:Archive):ArchivePreview {
  const frames=archive.frames,first=frames[0],last=frames[frames.length-1];
  return {count:frames.length,bytes:archive.sizeBytes,crc:checksumLabel(archive.checksum),
    durationSeconds:last.activeSeconds-first.activeSeconds,attempt:first.attempt.toString(),
    revision:first.revision.toString(),roster:first.cars.map(car=>car.actor.toString()),
    firstFrame:first.sourceFrame.toString(),lastFrame:last.sourceFrame.toString()};
}
export function archiveSizeForFrames(count:number):number {
  if(!Number.isInteger(count)||count<2||count>MAX_FRAMES)
    throw new RangeError('Frame count outside canonical archive bounds');
  return HEADER_BYTES+FRAME_BYTES*count+4;
}
export function validateArchiveBytes(bytes:Uint8Array):{valid:true;archive:Archive}|
  {valid:false;issue:ArchiveError} {
  try{return {valid:true,archive:parseArchive(bytes)};}
  catch(e){if(e instanceof ArchiveError)return {valid:false,issue:e};throw e;}
}
export function matchesCanonicalLayout():boolean {
  return CAR_BYTES===97&&FRAME_BYTES===622&&HEADER_BYTES===24;
}
