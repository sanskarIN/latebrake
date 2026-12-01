import {test} from 'node:test';
import assert from 'node:assert/strict';
import {fixtureArchive} from './fixtures.js';
import {ReplayTimeline} from '../src/timeline.js';
import {SessionShelf,SHELF_CAPACITY} from '../src/session-shelf.js';
import type {LocalLoadResult} from '../src/fileio.js';
function source(count:number):LocalLoadResult {
  const archive=fixtureArchive(count),timeline=new ReplayTimeline(archive);
  return {archive,timeline,filename:`source-${count}.lbrs`,sizeBytes:archive.sizeBytes,localOnly:true};
}
test('memory shelf is bounded to eight recordings by default',()=>{
  assert.equal(new SessionShelf().maxSessions,SHELF_CAPACITY);
  assert.throws(()=>new SessionShelf(9),RangeError);
  assert.throws(()=>new SessionShelf(0),RangeError);
});
test('source additions do not give imported records game authority',()=>{
  const shelf=new SessionShelf(),added=shelf.add(source(40));
  assert.equal(added.accepted,true);assert.equal(added.gameplayAffected,false);
  assert.equal(shelf.list()[0].nativeAuthenticated,false);
  assert.equal(shelf.selectedSource()?.archive.authoritative,false);
  assert.match(shelf.summarize(),/No network or persistent storage/);
});
test('same source checksum and extent deduplicates rather than storing twice',()=>{
  const shelf=new SessionShelf();const a=shelf.add(source(40));const b=shelf.add(source(40));
  assert.equal(a.accepted,true);assert.equal(b.status,'duplicate');
  assert.equal(a.key,b.key);assert.equal(shelf.size,1);
});
test('full shelf refuses insertion until explicit eviction',()=>{
  const shelf=new SessionShelf(3);
  for(const count of [20,30,40])assert.equal(shelf.add(source(count)).accepted,true);
  assert.equal(shelf.add(source(50)).status,'eviction-required');
  assert.equal(shelf.size,3);const first=shelf.at(0)!.key;
  const allowed=shelf.add(source(50),true);
  assert.equal(allowed.didEvict,true);assert.equal(shelf.size,3);
  assert.equal(shelf.read(first),null);
});
test('selection is deterministic and never destroys source evidence',()=>{
  const shelf=new SessionShelf(),first=shelf.add(source(40)).key!,
    second=shelf.add(source(60)).key!;
  assert.equal(shelf.select(first).accepted,true);
  assert.equal(shelf.selectedSource()?.timeline.size,40);
  assert.equal(shelf.select(second).accepted,true);
  assert.equal(shelf.selectedSource()?.timeline.size,60);
  assert.equal(shelf.select(99999).status,'missing');
});
test('removing active shelf selection falls back to latest retained source',()=>{
  const shelf=new SessionShelf();const a=shelf.add(source(40)).key!,
    b=shelf.add(source(50)).key!;
  assert.equal(shelf.remove(b).accepted,true);
  assert.equal(shelf.selectedKey,a);
  shelf.remove(a);assert.equal(shelf.selectedKey,null);
  assert.equal(shelf.selectedSource(),null);
});
test('clearExcept retains requested source without accidentally merging it',()=>{
  const shelf=new SessionShelf();const a=shelf.add(source(40)).key!;
  shelf.add(source(50));shelf.add(source(60));
  assert.equal(shelf.clearExcept(a).accepted,true);
  assert.equal(shelf.size,1);assert.equal(shelf.selectedSource()?.timeline.size,40);
});
test('clearing shelf removes in-memory references',()=>{
  const shelf=new SessionShelf();shelf.add(source(40));shelf.clear();
  assert.equal(shelf.size,0);assert.equal(shelf.retainedSourceBytes,0);
  assert.equal(shelf.selectedKey,null);
});
test('malformed imported record cannot be added',()=>{
  const shelf=new SessionShelf(),normal=source(30);
  const foreign={...normal,localOnly:false} as unknown as LocalLoadResult;
  assert.equal(shelf.add(foreign).status,'invalid');
  assert.equal(shelf.add({...normal,sizeBytes:0}).status,'invalid');
  assert.equal(shelf.size,0);
});
test('capacity accounting stays bounded with complete source arrays',()=>{
  const shelf=new SessionShelf();for(let i=21;i<29;i++)shelf.add(source(i));
  assert.ok(shelf.retainedSourceBytes<=shelf.maximumRetainedBytes);
  assert.equal(shelf.size,8);
});
