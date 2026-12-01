import {finite,speedKmh,type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';

export type Channel='speed'|'throttle'|'brake'|'steering'|'road'|
  'x'|'y'|'height'|'forward-velocity'|'lateral-velocity';
export interface ChannelInfo {
  readonly id:Channel;readonly name:string;readonly unit:string;
  readonly minimum:number|null;readonly maximum:number|null;
  readonly centerZero:boolean;readonly color:string;
}
export const CHANNELS:Readonly<Record<Channel,ChannelInfo>>={
  speed:{id:'speed',name:'Sampled speed',unit:'km/h',minimum:0,maximum:null,centerZero:false,color:'#34D399'},
  throttle:{id:'throttle',name:'Throttle',unit:'%',minimum:0,maximum:100,centerZero:false,color:'#60A5FA'},
  brake:{id:'brake',name:'Brake',unit:'%',minimum:0,maximum:100,centerZero:false,color:'#FB7185'},
  steering:{id:'steering',name:'Steering',unit:'%',minimum:-100,maximum:100,centerZero:true,color:'#FBBF24'},
  road:{id:'road',name:'Road contact confidence',unit:'%',minimum:80,maximum:100,centerZero:false,color:'#A78BFA'},
  x:{id:'x',name:'World X',unit:'m',minimum:null,maximum:null,centerZero:true,color:'#60A5FA'},
  y:{id:'y',name:'World Y',unit:'m',minimum:null,maximum:null,centerZero:true,color:'#F472B6'},
  height:{id:'height',name:'Height',unit:'m',minimum:null,maximum:null,centerZero:false,color:'#A78BFA'},
  'forward-velocity':{id:'forward-velocity',name:'Forward component',unit:'km/h',minimum:null,maximum:null,centerZero:true,color:'#34D399'},
  'lateral-velocity':{id:'lateral-velocity',name:'Sideways component',unit:'km/h',minimum:null,maximum:null,centerZero:true,color:'#FBBF24'}
};
export interface TelemetryPoint {
  readonly time:number;readonly sourceFrame:bigint;readonly value:number;
  readonly slot:Slot;readonly channel:Channel;
}
export interface TelemetrySeries {
  readonly channel:Channel;readonly slot:Slot;
  readonly points:readonly TelemetryPoint[];
  readonly min:number;readonly max:number;readonly mean:number;
  readonly sourceOnly:true;
}
export function channelValue(car:ReplayTimeline['frames'][number]['cars'][number],
  channel:Channel):number {
  switch(channel) {
    case 'speed':return speedKmh(car);
    case 'throttle':return car.throttle*100;
    case 'brake':return car.brake*100;
    case 'steering':return car.steering*100;
    case 'road':return car.roadConfidence*100;
    case 'x':return car.position.x/100;
    case 'y':return car.position.y/100;
    case 'height':return car.position.z/100;
    case 'forward-velocity':return (Math.cos(car.heading)*car.velocity.x+
      Math.sin(car.heading)*car.velocity.y)*0.036;
    case 'lateral-velocity':return (-Math.sin(car.heading)*car.velocity.x+
      Math.cos(car.heading)*car.velocity.y)*0.036;
  }
}
export function telemetrySeries(timeline:ReplayTimeline,slot:Slot,
  channel:Channel):TelemetrySeries {
  const points=timeline.frames.map(frame=>({time:frame.activeSeconds,
    sourceFrame:frame.sourceFrame,value:channelValue(frame.cars[slot],channel),slot,channel}));
  let min=Infinity,max=-Infinity,sum=0;
  for(const p of points){min=Math.min(min,p.value);max=Math.max(max,p.value);sum+=p.value;}
  return {channel,slot,points,min,max,mean:points.length?sum/points.length:0,sourceOnly:true};
}
/** Min/max decimation retains spikes, endpoints and chronological source ordering. */
export function downsampleExtrema(points:readonly TelemetryPoint[],limit:number):readonly TelemetryPoint[] {
  if(!Number.isInteger(limit)||limit<4)throw new RangeError('Invalid downsample size');
  if(points.length<=limit)return [...points];
  const result:TelemetryPoint[]=[points[0]];
  const interior=points.length-2;
  const buckets=Math.floor((limit-2)/2);
  for(let b=0;b<buckets;b++) {
    const from=1+Math.floor(b*interior/buckets);
    const to=1+Math.floor((b+1)*interior/buckets);
    if(from>=to)continue;
    let lowest=from,highest=from;
    for(let i=from+1;i<to;i++) {
      if(points[i].value<points[lowest].value)lowest=i;
      if(points[i].value>points[highest].value)highest=i;
    }
    result.push(points[Math.min(lowest,highest)]);
    if(lowest!==highest)result.push(points[Math.max(lowest,highest)]);
  }
  result.push(points[points.length-1]);
  return result;
}
export interface ChannelBounds {readonly min:number;readonly max:number;
  readonly ticks:readonly number[];}
export function axisBounds(series:readonly TelemetrySeries[],channel:Channel):ChannelBounds {
  const info=CHANNELS[channel];
  let min=info.minimum??Math.min(...series.map(s=>s.min));
  let max=info.maximum??Math.max(...series.map(s=>s.max));
  if(!finite(min)||!finite(max)){min=0;max=1;}
  if(min===max){const pad=Math.max(1,Math.abs(min)*0.1);min-=pad;max+=pad;}
  if(info.centerZero){min=Math.min(min,0);max=Math.max(max,0);}
  if(info.minimum===null||info.maximum===null) {
    const pad=(max-min)*0.08;
    if(info.minimum===null)min-=pad;
    if(info.maximum===null)max+=pad;
  }
  const ticks:Array<number>=[];
  for(let i=0;i<=5;i++)ticks.push(min+(max-min)*i/5);
  return {min,max,ticks};
}
export function nearestTelemetryPoint(series:TelemetrySeries,seconds:number):TelemetryPoint|null {
  if(!finite(seconds)||series.points.length===0)return null;
  let lo=0,hi=series.points.length;
  while(lo<hi){const mid=(lo+hi)>>1;
    if(series.points[mid].time<seconds)lo=mid+1;else hi=mid;}
  if(lo===0)return series.points[0];
  if(lo>=series.points.length)return series.points[series.points.length-1];
  return seconds-series.points[lo-1].time<=series.points[lo].time-seconds?
    series.points[lo-1]:series.points[lo];
}
export interface TelemetryOverlay {
  readonly series:readonly TelemetrySeries[];readonly xMin:number;
  readonly xMax:number;readonly yMin:number;readonly yMax:number;
  readonly channel:Channel;readonly absoluteTime:true;
}
export function buildOverlay(timeline:ReplayTimeline,slots:readonly Slot[],
  channel:Channel,comparison?:ReplayTimeline):TelemetryOverlay {
  const series=slots.map(slot=>telemetrySeries(timeline,slot,channel));
  if(comparison)for(const slot of slots)series.push(telemetrySeries(comparison,slot,channel));
  const axis=axisBounds(series,channel);
  return {series,xMin:timeline.firstSeconds,xMax:timeline.lastSeconds,
    yMin:axis.min,yMax:axis.max,channel,absoluteTime:true};
}
