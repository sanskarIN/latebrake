import {type Slot} from './domain.js';

export type Shortcut='toggle-play'|'step-prev'|'step-next'|'skip-prev'|'skip-next'|
  'next-event'|'clip-start'|'clip-end'|'fit-map'|'focus-slot';
export interface KeyboardCommand {readonly shortcut:Shortcut;readonly slot?:Slot;}
export function editableTarget(target:EventTarget|null):boolean {
  if(!(target instanceof Element))return false;
  const node=target.closest('input,textarea,select,[contenteditable="true"],[role="textbox"]');
  return Boolean(node);
}
export function resolveShortcut(event:KeyboardEvent):KeyboardCommand|null {
  if(editableTarget(event.target)||event.altKey||event.ctrlKey||event.metaKey)return null;
  if(event.key===' '||event.key==='Spacebar')return {shortcut:'toggle-play'};
  if(event.key==='ArrowLeft')return {shortcut:event.shiftKey?'skip-prev':'step-prev'};
  if(event.key==='ArrowRight')return {shortcut:event.shiftKey?'skip-next':'step-next'};
  if(event.key==='e'||event.key==='E')return {shortcut:'next-event'};
  if(event.key==='[')return {shortcut:'clip-start'};
  if(event.key===']')return {shortcut:'clip-end'};
  if(event.key==='0')return {shortcut:'fit-map'};
  if(/^[1-6]$/.test(event.key))return {shortcut:'focus-slot',slot:(Number(event.key)-1) as Slot};
  return null;
}
export function shouldHandleShortcut(event:KeyboardEvent):boolean {
  if(event.repeat || event.defaultPrevented)return false;
  if(document.querySelector('dialog[open]'))return false;
  if(event.target instanceof HTMLElement &&
    event.target.closest('button,a,[role="radio"],canvas') && event.key===' ')return false;
  return resolveShortcut(event)!==null;
}
