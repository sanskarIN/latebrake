import {ArchiveError,MAX_ARCHIVE_BYTES,type Archive} from './domain.js';
import {parseArchive} from './binary.js';
import {ReplayTimeline} from './timeline.js';

export interface LocalLoadResult {
  readonly archive:Archive;
  readonly timeline:ReplayTimeline;
  readonly filename:string;
  readonly sizeBytes:number;
  readonly localOnly:true;
}
export type FileLoadErrorKind='missing'|'extension'|'too-small'|'too-large'|
  'read-failed'|'archive-invalid';
export class LocalLoadError extends Error {
  constructor(readonly kind:FileLoadErrorKind,message:string,readonly causeError?:unknown){
    super(message);this.name='LocalLoadError';
  }
}
export function eligibleFile(file:File|null):FileLoadErrorKind|null {
  if(!file)return 'missing';
  if(!file.name.toLowerCase().endsWith('.lbrs'))return 'extension';
  if(file.size<28)return 'too-small';
  if(file.size>MAX_ARCHIVE_BYTES)return 'too-large';
  return null;
}
export async function loadLocalReplay(file:File|null,signal?:AbortSignal):Promise<LocalLoadResult> {
  const invalid=eligibleFile(file);
  if(invalid)throw new LocalLoadError(invalid,{
    missing:'Choose a local Replay Studio .lbrs file.',
    extension:'Choose a .lbrs v2 archive, not a generated source ZIP or game installer.',
    'too-small':'The file is too small for a replay archive.',
    'too-large':'The replay exceeds the portable archive size limit.',
    'read-failed':'Unable to read the selected local file.',
    'archive-invalid':'The archive did not pass source validation.'}[invalid]);
  if(!file)throw new LocalLoadError('missing','No file selected');
  if(signal?.aborted)throw new DOMException('Cancelled','AbortError');
  let bytes:Uint8Array;
  try {bytes=new Uint8Array(await file.arrayBuffer());}
  catch(e){throw new LocalLoadError('read-failed','Unable to read local file bytes.',e);}
  if(signal?.aborted)throw new DOMException('Cancelled','AbortError');
  if(bytes.byteLength!==file.size)throw new LocalLoadError('read-failed','File changed while reading.');
  try {
    const archive=parseArchive(bytes,{abort:signal});
    return {archive,timeline:new ReplayTimeline(archive),filename:file.name,
      sizeBytes:file.size,localOnly:true};
  } catch(error) {
    if(error instanceof ArchiveError)throw new LocalLoadError('archive-invalid',
      `Invalid source archive: ${error.reason} at ${error.stage}` +
      (error.frameIndex===null?'':` (frame ${error.frameIndex})`),error);
    throw error;
  }
}
export function filenameLabel(name:string,max=65):string {
  const safe=name.replace(/[\u0000-\u001f]/g,'');
  return safe.length<=max?safe:safe.slice(0,max-1)+'…';
}
export function formatBytes(bytes:number):string {
  return bytes<1024?`${bytes} B`:`${(bytes/1024).toFixed(1)} KB`;
}
