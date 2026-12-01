import * as path from 'node:path';

// Reject the root itself, parent traversal and paths on other drives.
// Use the selected host's separator: Windows returns backslashes from relative().
export function inside(directory, file, pathApi = path) {
  const subpath = pathApi.relative(directory, file);
  return subpath.length > 0 &&
    subpath !== '..' &&
    !subpath.startsWith('..' + pathApi.sep) &&
    !pathApi.isAbsolute(subpath);
}
