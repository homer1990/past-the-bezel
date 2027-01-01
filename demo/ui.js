/* SPDX-License-Identifier: MPL-2.0
  This Source Code Form is subject to the terms of the Mozilla Public
  License, v. 2.0. If a copy of the MPL was not distributed with this
  file, You can obtain one at https://mozilla.org/MPL/2.0/. */
'use strict';

const state = new Handoff();
const byId = id => document.getElementById(id);
const editor = byId('editor');
const note = editor.querySelector('textarea');
const room = byId('room');
const displays = [...room.querySelectorAll('article')];
const names = { desk: 'Desk monitor', xr: 'Headset', wall: 'Wall display' };
let timer;
let drag;

function render(message) {
  for (const display of displays) {
    const id = display.dataset.id;
    const active = id === state.current;
    const waiting = id === state.pending?.target;
    const offline = id === 'xr' && !state.xrOnline;
    display.classList.toggle('active', active);
    display.classList.toggle('pending', waiting);
    display.classList.toggle('offline', offline);

    const button = display.querySelector('.send');
    button.hidden = active;
    button.disabled = offline || Boolean(state.pending);
    button.querySelector('span').textContent = offline ? 'Disconnected' :
      waiting ? 'Waiting for frame…' : state.pending ? 'Move pending' : 'Move here';

    const surface = display.querySelector('.surface');
    if (active && editor.parentElement !== surface) {
      // Keep exactly one editor and transfer the selection along with it.
      const { selectionStart, selectionEnd, selectionDirection, scrollTop } = note;
      surface.append(editor);
      note.focus({ preventScroll: true });
      note.setSelectionRange(selectionStart, selectionEnd, selectionDirection);
      note.scrollTop = scrollTop;
    }
  }
  byId('link').textContent = state.xrOnline ? 'Disconnect headset' : 'Reconnect headset';
  byId('cancel').hidden = !state.pending;
  byId('owner').textContent = names[state.current];
  byId('event').textContent = message;
}

function scheduleFrame() {
  clearTimeout(timer);
  if (!state.pending || byId('hold').checked) return;
  const { id, target } = state.pending;
  timer = setTimeout(() => {
    if (state.acknowledge(id)) render(names[target] + ' displayed the first frame and took control.');
  }, 650);
}

function move(target) {
  if (state.request(target) === null) return;
  render('Waiting for ' + names[target].toLowerCase() + '. The current display keeps control.');
  scheduleFrame();
}

function cancelMove() {
  if (!state.pending || !state.cancel(state.pending.id)) return;
  clearTimeout(timer);
  render('Move cancelled. The note stayed where it was.');
  note.focus({ preventScroll: true });
}

for (const display of displays) {
  display.querySelector('.send').onclick = () => move(display.dataset.id);
}

byId('hold').onchange = scheduleFrame;
byId('cancel').onclick = cancelMove;
byId('link').onclick = () => {
  stopDrag();
  const wasActive = state.current === 'xr';
  const wasTarget = state.pending?.target === 'xr';
  state.setHeadsetOnline(!state.xrOnline);
  if (!state.pending) clearTimeout(timer);
  if (wasActive) render('Headset lost. The desk recovered the note and input.');
  else if (wasTarget) render('Headset lost before the first frame. The note stayed put.');
  else render(state.xrOnline ? 'Headset reconnected. Control stayed with the current display.' :
    'Headset disconnected. Other displays are still available.');
};

// Keep the original in place while the user previews a destination.
const handle = byId('handle');
function targetAt(event) {
  const display = document.elementFromPoint(event.clientX, event.clientY)?.closest('article');
  if (display && !display.matches('.offline, .active')) return display;
}

function updateDrag(event) {
  if (event.pointerId !== drag?.pointerId) return;
  drag.ghost.style.left = event.clientX + 10 + 'px';
  drag.ghost.style.top = event.clientY + 10 + 'px';
  const target = targetAt(event);
  for (const display of displays) display.classList.toggle('target', display === target);
}

function stopDrag() {
  if (!drag) return;
  const { ghost, pointerId } = drag;
  drag = null;
  ghost.remove();
  if (handle.hasPointerCapture(pointerId)) handle.releasePointerCapture(pointerId);
  room.classList.remove('dragging');
  for (const display of displays) display.classList.remove('target');
}

handle.onpointerdown = event => {
  if (event.button !== 0 || drag || state.pending) return;
  handle.setPointerCapture(event.pointerId);
  const ghost = document.createElement('div');
  ghost.id = 'ghost';
  ghost.textContent = 'Bench notes';
  ghost.setAttribute('aria-hidden', 'true');
  document.body.append(ghost);
  drag = { ghost, pointerId: event.pointerId };
  room.classList.add('dragging');
  updateDrag(event);
};
handle.onpointermove = updateDrag;
handle.onpointerup = event => {
  if (event.pointerId !== drag?.pointerId) return;
  const target = targetAt(event);
  stopDrag();
  if (target) move(target.dataset.id);
};
handle.onpointercancel = handle.onlostpointercapture = stopDrag;
window.addEventListener('blur', stopDrag);
document.addEventListener('keydown', event => {
  if (event.key !== 'Escape') return;
  stopDrag();
  cancelMove();
});
render('The editor is running on the desk computer.');
