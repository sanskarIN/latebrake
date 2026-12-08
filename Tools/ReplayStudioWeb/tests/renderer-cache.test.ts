import {test} from 'node:test';
import assert from 'node:assert/strict';
import {CAR_COUNT,type Point2,type Slot} from '../src/domain.js';
import {samplePolyline,worldToScreen} from '../src/geometry.js';
import {buildHeatmap,cellMetric,colorForValue,heatmapLegend,heatmapPoint} from '../src/heatmap.js';
import {DEFAULT_MAP,ReplayMapCanvas,type MapFrame} from '../src/renderer.js';
import {ReplayTimeline} from '../src/timeline.js';
import {fixtureArchive} from './fixtures.js';

class CountedTimeline extends ReplayTimeline {
  sampleCalls=0;
  sampledFrames=0;
  override samplePath(slot:Slot,range?:Parameters<ReplayTimeline['samplePath']>[1]) {
    const result=super.samplePath(slot,range);
    this.sampleCalls++;
    this.sampledFrames+=result.length;
    return result;
  }
}

function recordingCanvas() {
  const comparison:Point2[][]=[],rectangles:{color:string;values:number[]}[]=[],labels:string[]=[];
  const listeners=new Map<string,(event:WheelEvent)=>void>();
  const noOp=()=>{};
  let dash:number[]=[],path:Point2[]=[];
  const ctx={
    fillStyle:'',
    setTransform:noOp,save:noOp,restore:noOp,translate:noOp,scale:noOp,rotate:noOp,
    beginPath(){path=[];},closePath:noOp,arc:noOp,fill:noOp,
    setLineDash(pattern:number[]){dash=pattern;},
    moveTo(x:number,y:number){path.push({x,y});},
    lineTo(x:number,y:number){path.push({x,y});},
    stroke(){if(dash[0]===5&&dash[1]===6)comparison.push(path);},
    fillRect(...values:number[]){if(this.fillStyle.startsWith('hsla('))
      rectangles.push({color:this.fillStyle,values});},
    fillText(label:string){labels.push(label);}
  };
  const canvas={
    getContext:()=>ctx,getBoundingClientRect:()=>({width:800,height:500}),
    addEventListener(name:string,listener:(event:WheelEvent)=>void){listeners.set(name,listener);}
  } as unknown as HTMLCanvasElement;
  return {canvas,comparison,rectangles,labels,
    zoom(){listeners.get('wheel')!({offsetX:100,offsetY:120,deltaY:-5,preventDefault:noOp} as WheelEvent);}};
}

function drawFrame(showComparison:boolean):MapFrame {
  return {primary:null,secondary:null,selection:null,
    options:{...DEFAULT_MAP,paths:false,grid:false,showComparison}};
}

test('comparison reuses bounded world-space trails across redraw and zoom',()=>{
  const rec=recordingCanvas(),renderer=new ReplayMapCanvas(rec.canvas);
  renderer.load(new ReplayTimeline(fixtureArchive()));
  const second=new CountedTimeline(fixtureArchive(480));
  renderer.setComparison(second);
  renderer.draw(drawFrame(false));
  assert.equal(second.sampleCalls,0);
  renderer.draw(drawFrame(true));
  assert.equal(second.sampleCalls,CAR_COUNT);
  assert.equal(second.sampledFrames,CAR_COUNT*480);
  const reference=new ReplayTimeline(second.archive);
  const expected=Array.from({length:CAR_COUNT},(_,slot)=>
    samplePolyline(reference,slot as Slot,400));
  const checkCoordinates=()=>{
    const transform=renderer.getTransform()!;
    assert.deepEqual(rec.comparison,expected.map(line=>
      line.points.map(point=>{
        const p=worldToScreen(point,transform);
        return {x:p.x,y:p.y};
      })));
  };
  checkCoordinates();
  renderer.setComparison(second);
  rec.zoom();rec.comparison.length=0;
  renderer.draw(drawFrame(true));
  checkCoordinates();
  assert.equal(second.sampleCalls,CAR_COUNT);
  renderer.setComparison(null);rec.comparison.length=0;
  renderer.draw(drawFrame(true));
  assert.deepEqual(rec.comparison,[]);
  const replacement=new CountedTimeline(fixtureArchive(450));
  assert.equal(replacement.attempt,second.attempt);
  assert.equal(replacement.revision,second.revision);
  renderer.setComparison(replacement);
  renderer.draw(drawFrame(true));
  assert.equal(replacement.sampledFrames,CAR_COUNT*450);
  assert.equal(second.sampleCalls,CAR_COUNT);
});

test('heatmap preserves per-cell colors and coordinates across transforms and invalidates on source/metric',()=>{
  const rec=recordingCanvas(),renderer=new ReplayMapCanvas(rec.canvas);
  const first=new ReplayTimeline(fixtureArchive(60)),second=new ReplayTimeline(fixtureArchive(12));
  renderer.load(first);renderer.setHeatmap('speed');
  const check=(timeline:ReplayTimeline,metric:'speed'|'brake')=>{
    rec.rectangles.length=0;rec.labels.length=0;
    renderer.draw(drawFrame(false));
    const grid=buildHeatmap(timeline,{metric,excludeStationary:false});
    const legend=heatmapLegend(grid),transform=renderer.getTransform()!;
    const width=Math.max(1,(grid.bounds.maxX-grid.bounds.minX)/grid.width*transform.scale);
    const height=Math.max(1,(grid.bounds.maxY-grid.bounds.minY)/grid.height*transform.scale);
    assert.deepEqual(rec.rectangles,grid.cells.filter(cell=>cell.samples>0).map(cell=>{
      const screen=worldToScreen(heatmapPoint(grid,cell.x,cell.y),transform);
      return {color:colorForValue(cellMetric(cell,metric),legend.minimum,legend.maximum,0.48),
        values:[screen.x-width/2,screen.y-height/2,width+1,height+1]};
    }));
    assert.ok(rec.labels.includes(`${legend.label}: ${legend.occupiedCells} occupied cells`));
  };
  check(first,'speed');
  rec.zoom();check(first,'speed');
  renderer.setHeatmap('brake');check(first,'brake');
  renderer.load(second);check(second,'brake');
  renderer.setHeatmap(null);rec.rectangles.length=0;
  renderer.draw(drawFrame(false));
  assert.deepEqual(rec.rectangles,[]);
});
