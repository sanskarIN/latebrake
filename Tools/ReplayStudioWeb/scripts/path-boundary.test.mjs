import {test} from 'node:test';
import assert from 'node:assert/strict';
import {posix, win32} from 'node:path';
import {inside} from './path-boundary.mjs';

for (const [platform, paths, root] of [
  ['POSIX', posix, '/work/latebrake/dist'],
  ['Windows', win32, 'C:\\work\\latebrake\\dist'],
]) {
  test(`${platform} accepts nested distributable sources`, () => {
    assert.equal(inside(root, paths.join(root, 'src', 'main.js'), paths), true);
    assert.equal(inside(root, paths.join(root, '.hidden.js'), paths), true);
  });

  test(`${platform} rejects root, siblings and traversal`, () => {
    assert.equal(inside(root, root, paths), false);
    assert.equal(inside(root, paths.join(root, '..', 'escape.js'), paths), false);
    assert.equal(inside(root, paths.join(root + '-other', 'escape.js'), paths), false);
  });
}

test('Windows rejects cross-drive and UNC-share escapes', () => {
  assert.equal(inside('C:\\work\\dist', 'D:\\outside\\module.js', win32), false);
  assert.equal(inside('\\\\server\\share\\dist', '\\\\server\\other\\module.js', win32), false);
});
