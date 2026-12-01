import {CAR_COUNT,clamp,finite,speedKmh,type Point2,type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';
import {trackBounds,type Bounds} from './geometry.js';
export type HeatmapMetric='occupancy'|'speed'|'brake'|'steering'|'road-confidence';
export interface HeatCell {
  readonly x:number;readonly y:number;readonly samples:number;
  readonly speedKmh:number;readonly brake:number;readonly absSteering:number;
  readonly roadConfidence:number;readonly timeSeconds:number;
}
export interface HeatmapGrid {
  readonly width:number;readonly height:number;readonly bounds:Bounds;
  readonly cells:readonly HeatCell[];readonly nonempty:number;
  readonly totalSamples:number;readonly maximumOccupancy:number;
  readonly metric:HeatmapMetric;readonly sourceOnly:true;
  readonly officialTrackLimits:false;
}
interface MutableCell {x:number;y:number;samples:number;speedSum:number;
  brakeSum:number;steerSum:number;roadSum:number;timeSum:number;}
export interface HeatmapOptions {
  readonly width?:number;readonly height?:number;readonly slots?:readonly Slot[];
  readonly metric?:HeatmapMetric;readonly excludeStationary?:boolean;
}
export function buildHeatmap(timeline:ReplayTimeline,options:HeatmapOptions={}):HeatmapGrid {
  const width=options.width??32,height=options.height??20;
  if(!Number.isInteger(width)||!Number.isInteger(height)||width<2||width>128||
    height<2||height>128||width*height>8192)
    throw new RangeError('Heatmap dimension exceeds fixed rendering budget');
  const slots=options.slots??[0,1,2,3,4,5];
  if(slots.length<1||slots.length>CAR_COUNT||new Set(slots).size!==slots.length||
    slots.some(slot=>!Number.isInteger(slot)||slot<0||slot>=CAR_COUNT))
    throw new RangeError('Heatmap car selection is invalid');
  const metric=options.metric??'occupancy';
  if(!(['occupancy','speed','brake','steering','road-confidence'] as HeatmapMetric[]).includes(metric))
    throw new RangeError('Unknown heatmap signal');
  const bounds=trackBounds(timeline,slots,0.01);
  const spanX=Math.max(1,bounds.maxX-bounds.minX),spanY=Math.max(1,bounds.maxY-bounds.minY);
  const raw:Array<MutableCell>=Array.from({length:width*height},(_,index)=>({
    x:index%width,y:Math.floor(index/width),samples:0,speedSum:0,
    brakeSum:0,steerSum:0,roadSum:0,timeSum:0}));
  let total=0,maximum=0;
  for(let frameIndex=0;frameIndex<timeline.size;frameIndex++) {
    const frame=timeline.frames[frameIndex];
    const dt=frameIndex>0?frame.activeSeconds-timeline.frames[frameIndex-1].activeSeconds:
      frame.deltaSeconds;
    for(const slot of slots) {
      const car=frame.cars[slot],speed=speedKmh(car);
      if(options.excludeStationary&&speed<5)continue;
      const x=clamp(Math.floor((car.position.x-bounds.minX)/spanX*width),0,width-1),
        y=clamp(Math.floor((car.position.y-bounds.minY)/spanY*height),0,height-1);
      const cell=raw[y*width+x];
      cell.samples++;cell.speedSum+=speed;cell.brakeSum+=car.brake;
      cell.steerSum+=Math.abs(car.steering);cell.roadSum+=car.roadConfidence;
      cell.timeSum+=dt;maximum=Math.max(maximum,cell.samples);total++;
    }
  }
  const cells=raw.map(cell=>({x:cell.x,y:cell.y,samples:cell.samples,
    speedKmh:cell.samples?cell.speedSum/cell.samples:0,
    brake:cell.samples?cell.brakeSum/cell.samples:0,
    absSteering:cell.samples?cell.steerSum/cell.samples:0,
    roadConfidence:cell.samples?cell.roadSum/cell.samples:0,
    timeSeconds:cell.timeSum}));
  const nonempty=cells.filter(cell=>cell.samples>0).length;
  return {width,height,bounds,cells,nonempty,totalSamples:total,
    maximumOccupancy:maximum,metric,sourceOnly:true,officialTrackLimits:false};
}
export function cellAt(grid:HeatmapGrid,x:number,y:number):HeatCell|null {
  if(!Number.isInteger(x)||!Number.isInteger(y)||x<0||y<0||x>=grid.width||y>=grid.height)
    return null;
  return grid.cells[y*grid.width+x];
}
export function cellMetric(cell:HeatCell,metric:HeatmapMetric):number {
  switch(metric){
    case 'occupancy':return cell.samples;
    case 'speed':return cell.speedKmh;
    case 'brake':return cell.brake;
    case 'steering':return cell.absSteering;
    case 'road-confidence':return cell.roadConfidence;
  }
}
export function colorForValue(value:number,minimum:number,maximum:number,
  alpha=0.8):string {
  if(!finite(value)||!finite(minimum)||!finite(maximum)||maximum<minimum)return 'rgba(0,0,0,0)';
  const proportion=maximum>minimum?clamp((value-minimum)/(maximum-minimum),0,1):0.5;
  const hue=220-180*proportion;
  return `hsla(${hue.toFixed(0)},85%,60%,${clamp(alpha,0,1).toFixed(3)})`;
}
export interface HeatmapLegend {minimum:number;maximum:number;mean:number;
  occupiedCells:number;sampledCells:number;label:string;}
export function heatmapLegend(grid:HeatmapGrid):HeatmapLegend {
  const values=grid.cells.filter(c=>c.samples>0).map(c=>cellMetric(c,grid.metric));
  return {minimum:values.length?Math.min(...values):0,
    maximum:values.length?Math.max(...values):0,
    mean:values.length?values.reduce((s,n)=>s+n,0)/values.length:0,
    occupiedCells:grid.nonempty,sampledCells:grid.totalSamples,
    label:grid.metric==='occupancy'?'Samples per cell':
      grid.metric==='speed'?'Sampled speed (km/h)':
      grid.metric==='brake'?'Mean brake input':
      grid.metric==='steering'?'Mean absolute steering':'Mean road confidence'};
}
/** The heatmap is view-only; it is not a collision map or authoritative track. */
export function heatmapPoint(grid:HeatmapGrid,x:number,y:number):Point2 {
  return {x:grid.bounds.minX+(x+0.5)*(grid.bounds.maxX-grid.bounds.minX)/grid.width,
    y:grid.bounds.minY+(y+0.5)*(grid.bounds.maxY-grid.bounds.minY)/grid.height};
}
