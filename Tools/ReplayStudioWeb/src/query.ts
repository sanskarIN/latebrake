import {CAR_COUNT,EPS,finite,distance3,speedKmh,validSlot,
  type Slot,type Frame,type TimeWindow} from './domain.js';
import {ReplayTimeline} from './timeline.js';

export type QueryField='speed-kmh'|'brake'|'throttle'|'steering'|'abs-steering'|
  'road-confidence'|'pair-distance-m'|'speed-change-kmh'|'elapsed-seconds'|
  'source-frame-gap'|'sideways-speed-kmh'|'forward-speed-kmh';
export type QueryOperator='gt'|'gte'|'lt'|'lte'|'eq'|'between';
export type QueryMatch='all'|'any';
export interface QueryClause {
  readonly field:QueryField;readonly operator:QueryOperator;
  readonly value:number;readonly maximum?:number;
}
export interface EvidenceQuery {
  readonly slots:readonly Slot[];
  readonly pairWith?:Slot;
  readonly clauses:readonly QueryClause[];
  readonly match:QueryMatch;
  readonly time?:TimeWindow;
  readonly offset:number;
  readonly limit:number;
}
export interface QueryRow {
  readonly sourceFrame:bigint;readonly frameIndex:number;
  readonly activeSeconds:number;readonly slot:Slot;
  readonly fields:Readonly<Record<QueryField,number>>;
  readonly matchedClauses:number;readonly sourceOnly:true;
  readonly officialClassification:false;
}
export interface QueryPage {
  readonly valid:boolean;readonly error:string|null;
  readonly matched:number;readonly shown:number;readonly totalPossible:number;
  readonly offset:number;readonly hasMore:boolean;readonly nextOffset:number|null;
  readonly rows:readonly QueryRow[];readonly sourceOnly:true;
}
export interface QueryEpisode {
  readonly slot:Slot;readonly fromFrame:bigint;readonly toFrame:bigint;
  readonly startSeconds:number;readonly endSeconds:number;
  readonly samples:number;readonly durationSeconds:number;
  readonly peakObservedValue:number;readonly sourceOnly:true;
}
export const QUERY_FIELDS:readonly QueryField[]=[
  'speed-kmh','brake','throttle','steering','abs-steering','road-confidence',
  'pair-distance-m','speed-change-kmh','elapsed-seconds','source-frame-gap',
  'sideways-speed-kmh','forward-speed-kmh'];
export const QUERY_OPERATORS:readonly QueryOperator[]=['gt','gte','lt','lte','eq','between'];
export const DEFAULT_QUERY:EvidenceQuery={slots:[0],clauses:[{
  field:'speed-kmh',operator:'gte',value:30}],match:'all',offset:0,limit:60};
export function validateQuery(query:EvidenceQuery):string|null {
  if(!Array.isArray(query.slots)||query.slots.length===0||query.slots.length>CAR_COUNT||
    query.slots.some(s=>!validSlot(s))||new Set(query.slots).size!==query.slots.length)
    return 'Select between one and six distinct car slots';
  if(query.pairWith!==undefined&&!validSlot(query.pairWith))return 'Invalid paired car slot';
  if(query.pairWith!==undefined&&query.slots.length===1&&query.slots[0]===query.pairWith)
    return 'Pair distance requires two different car slots';
  if(!Array.isArray(query.clauses)||query.clauses.length===0||query.clauses.length>12)
    return 'Provide 1–12 bounded filter clauses';
  if(query.match!=='all'&&query.match!=='any')return 'Invalid boolean query mode';
  if(!Number.isInteger(query.offset)||query.offset<0||query.offset>100000)
    return 'Invalid pagination offset';
  if(!Number.isInteger(query.limit)||query.limit<1||query.limit>240)
    return 'Result page length must be 1–240';
  if(query.time&&(!finite(query.time.start)||!finite(query.time.end)||
    query.time.start<0||query.time.end<=query.time.start))
    return 'Invalid query time range';
  for(const clause of query.clauses) {
    if(!QUERY_FIELDS.includes(clause.field)||!QUERY_OPERATORS.includes(clause.operator)||
      !finite(clause.value))return 'Invalid filter clause';
    if(clause.operator==='between'&&
      (!finite(clause.maximum??NaN)||clause.maximum!<clause.value))
      return 'Between requires an upper bound';
    if(clause.field==='pair-distance-m'&&query.pairWith===undefined)
      return 'Pair distance requires another car';
    if(clause.field==='road-confidence'&&
      (clause.value<0||clause.value>1))return 'Road confidence must be 0..1';
  }
  return null;
}
export function queryOperator(value:number,clause:QueryClause):boolean {
  if(!finite(value))return false;
  switch(clause.operator) {
    case 'gt':return value>clause.value;
    case 'gte':return value>=clause.value;
    case 'lt':return value<clause.value;
    case 'lte':return value<=clause.value;
    case 'eq':return Math.abs(value-clause.value)<=EPS;
    case 'between':return value>=clause.value&&value<=clause.maximum!;
  }
}
export function queryFields(frame:Frame,prev:Frame|null,slot:Slot,
  pairWith:Slot|undefined,firstSeconds:number):Readonly<Record<QueryField,number>> {
  const car=frame.cars[slot],speed=speedKmh(car),dt=prev?frame.activeSeconds-prev.activeSeconds:0;
  const forward=(Math.cos(car.heading)*car.velocity.x+
    Math.sin(car.heading)*car.velocity.y)*0.036;
  const sideways=(-Math.sin(car.heading)*car.velocity.x+
    Math.cos(car.heading)*car.velocity.y)*0.036;
  return {
    'speed-kmh':speed,'brake':car.brake,'throttle':car.throttle,
    'steering':car.steering,'abs-steering':Math.abs(car.steering),
    'road-confidence':car.roadConfidence,
    'pair-distance-m':pairWith===undefined||pairWith===slot?NaN:
      distance3(car.position,frame.cars[pairWith].position)/100,
    'speed-change-kmh':prev&&dt>EPS?speed-speedKmh(prev.cars[slot]):0,
    'elapsed-seconds':frame.activeSeconds-firstSeconds,
    'source-frame-gap':prev?Number(frame.sourceFrame-prev.sourceFrame-1n):0,
    'sideways-speed-kmh':sideways,'forward-speed-kmh':forward
  };
}
function matches(fields:Readonly<Record<QueryField,number>>,query:EvidenceQuery):number {
  let matched=0;
  for(const clause of query.clauses)
    if(queryOperator(fields[clause.field],clause))matched++;
  return matched;
}
export function runEvidenceQuery(timeline:ReplayTimeline,query:EvidenceQuery):QueryPage {
  const invalid=validateQuery(query);
  if(invalid)return {valid:false,error:invalid,matched:0,shown:0,totalPossible:0,
    offset:query.offset,hasMore:false,nextOffset:null,rows:[],sourceOnly:true};
  const rows:Array<QueryRow>=[];
  let matchesTotal=0,totalPossible=0;
  for(let index=0;index<timeline.frames.length;index++) {
    const frame=timeline.frames[index],prev=index?timeline.frames[index-1]:null;
    if(query.time&&(frame.activeSeconds<query.time.start||frame.activeSeconds>query.time.end))continue;
    for(const slot of query.slots) {
      totalPossible++;
      const fields=queryFields(frame,prev,slot,query.pairWith,timeline.firstSeconds);
      const matching=matches(fields,query);
      const accepted=query.match==='all'?matching===query.clauses.length:matching>0;
      if(!accepted)continue;
      if(matchesTotal>=query.offset&&rows.length<query.limit)
        rows.push({sourceFrame:frame.sourceFrame,frameIndex:index,
          activeSeconds:frame.activeSeconds,slot,fields,matchedClauses:matching,
          sourceOnly:true,officialClassification:false});
      matchesTotal++;
    }
  }
  const nextOffset=query.offset+rows.length;
  return {valid:true,error:null,matched:matchesTotal,shown:rows.length,totalPossible,
    offset:query.offset,hasMore:nextOffset<matchesTotal,
    nextOffset:nextOffset<matchesTotal?nextOffset:null,rows,sourceOnly:true};
}
/** Contiguous source evidence episodes; gaps cannot be silently bridged. */
export function queryEpisodes(timeline:ReplayTimeline,query:EvidenceQuery,
  field:QueryField):readonly QueryEpisode[] {
  const invalid=validateQuery(query);
  if(invalid||!QUERY_FIELDS.includes(field))return [];
  const results:Array<QueryEpisode>=[];
  for(const slot of query.slots) {
    let start:QueryRow|null=null,prev:QueryRow|null=null,count=0,peak=0;
    const flush=()=>{
      if(start&&prev)results.push({slot,fromFrame:start.sourceFrame,
        toFrame:prev.sourceFrame,startSeconds:start.activeSeconds,
        endSeconds:prev.activeSeconds,samples:count,
        durationSeconds:prev.activeSeconds-start.activeSeconds,
        peakObservedValue:peak,sourceOnly:true});
      start=null;prev=null;count=0;peak=0;
    };
    for(let index=0;index<timeline.frames.length;index++) {
      const frame=timeline.frames[index],previous=index?timeline.frames[index-1]:null;
      if(query.time&&(frame.activeSeconds<query.time.start||
        frame.activeSeconds>query.time.end)){flush();continue;}
      const fields=queryFields(frame,previous,slot,query.pairWith,timeline.firstSeconds);
      const matching=matches(fields,query);
      if(query.match==='all'?matching!==query.clauses.length:matching===0){flush();continue;}
      const row:QueryRow={sourceFrame:frame.sourceFrame,frameIndex:index,
        activeSeconds:frame.activeSeconds,slot,fields,matchedClauses:matching,
        sourceOnly:true,officialClassification:false};
      if(prev&&(row.sourceFrame-prev.sourceFrame>1n ||
        row.activeSeconds-prev.activeSeconds>0.1+EPS))flush();
      if(!start)start=row;
      count++;peak=Math.max(peak,Math.abs(fields[field]));prev=row;
    }
    flush();
  }
  return results.sort((a,b)=>a.startSeconds-b.startSeconds||a.slot-b.slot);
}
export function queryPageLabel(page:QueryPage):string {
  if(!page.valid)return page.error??'Invalid query';
  if(!page.matched)return 'No source samples match the query';
  return `${page.offset+1}–${page.offset+page.shown} of ${page.matched} source matches`;
}
export function pageQuery(query:EvidenceQuery,page:QueryPage):EvidenceQuery|null {
  return page.valid&&page.nextOffset!==null?{...query,offset:page.nextOffset}:null;
}
export function previousPage(query:EvidenceQuery):EvidenceQuery {
  return {...query,offset:Math.max(0,query.offset-query.limit)};
}
