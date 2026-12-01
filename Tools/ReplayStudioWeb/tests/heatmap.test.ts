import {test} from 'node:test';
import assert from 'node:assert/strict';
import {ReplayTimeline} from '../src/timeline.js';
import {buildHeatmap,cellAt,cellMetric,colorForValue,heatmapLegend,
  heatmapPoint} from '../src/heatmap.js';
import {fixtureArchive} from './fixtures.js';
const t=()=>new ReplayTimeline(fixtureArchive(70));
test('all six cars occupy bounded spatial bins without inferred track limits',()=>{
  const grid=buildHeatmap(t());
  assert.equal(grid.width,32);assert.equal(grid.height,20);
  assert.equal(grid.cells.length,640);assert.equal(grid.totalSamples,420);
  assert.ok(grid.nonempty>0);assert.ok(grid.maximumOccupancy>=1);
  assert.equal(grid.sourceOnly,true);assert.equal(grid.officialTrackLimits,false);
  assert.equal(grid.cells.reduce((s,c)=>s+c.samples,0),420);
});
test('single-car heatmap isolates its lane and retains units',()=>{
  const grid=buildHeatmap(t(),{width:16,height:12,slots:[3],metric:'speed'});
  assert.equal(grid.totalSamples,70);
  assert.equal(grid.cells.length,192);
  assert.ok(grid.cells.some(c=>c.samples>0&&Math.abs(c.speedKmh-3.6)<1e-7));
  assert.ok(heatmapLegend(grid).label.includes('km/h'));
});
test('occupancy and metric values are finite for every cell',()=>{
  const grid=buildHeatmap(t(),{metric:'brake'});
  for(const cell of grid.cells) {
    assert.ok(Number.isFinite(cell.samples));
    assert.ok(Number.isFinite(cellMetric(cell,'occupancy')));
    assert.ok(Number.isFinite(cellMetric(cell,'brake')));
    assert.ok(Number.isFinite(cellMetric(cell,'steering')));
    assert.ok(Number.isFinite(cellMetric(cell,'road-confidence')));
  }
});
test('dimension and slot allocations are strictly capped',()=>{
  assert.throws(()=>buildHeatmap(t(),{width:200}),RangeError);
  assert.throws(()=>buildHeatmap(t(),{height:200}),RangeError);
  assert.throws(()=>buildHeatmap(t(),{width:128,height:128}),RangeError);
  assert.throws(()=>buildHeatmap(t(),{slots:[0,0]}),RangeError);
  assert.throws(()=>buildHeatmap(t(),{slots:[]}),RangeError);
});
test('grid cell lookup is bounded and world coordinates remain within observed bounds',()=>{
  const grid=buildHeatmap(t(),{width:8,height:8});
  assert.equal(cellAt(grid,-1,0),null);
  assert.equal(cellAt(grid,0,8),null);
  assert.equal(cellAt(grid,8,0),null);
  assert.ok(cellAt(grid,0,0));
  for(let y=0;y<8;y++)for(let x=0;x<8;x++){
    const p=heatmapPoint(grid,x,y);
    assert.ok(p.x>=grid.bounds.minX&&p.x<=grid.bounds.maxX);
    assert.ok(p.y>=grid.bounds.minY&&p.y<=grid.bounds.maxY);
  }
});
test('color encoding never emits nonfinite colors',()=>{
  assert.equal(colorForValue(NaN,0,1),'rgba(0,0,0,0)');
  assert.ok(colorForValue(0.5,0,1).startsWith('hsla('));
  assert.ok(colorForValue(999,0,1).includes('0.800'));
});
