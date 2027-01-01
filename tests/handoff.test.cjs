// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const Handoff = require('../demo/handoff.js');

test('one owner keeps input until the matching acknowledgement', () => {
  const h = new Handoff();
  assert.equal(h.current, 'desk');
  assert.equal(h.pending, null);
  assert.equal(h.xrOnline, true);
  assert.equal(h.acknowledge(), false);
  assert.equal(h.cancel(), false);
  assert.equal(h.request('desk'), null);
  assert.equal(h.request('unknown'), null);

  const id = h.request('xr');
  assert.ok(Number.isInteger(id) && id > 0);
  assert.equal(h.request('wall'), null);
  assert.equal(h.acknowledge(String(id)), false);
  assert.equal(h.cancel(id + 1), false);
  assert.equal(h.current, 'desk');
  assert.deepEqual(h.pending, { id, target: 'xr' });
  assert.equal(h.acknowledge(id), true);
  assert.equal(h.current, 'xr');
  assert.equal(h.pending, null);
  assert.equal(h.acknowledge(id), false);
  assert.equal(h.cancel(id), false);
});

test('callers cannot change ownership or redirect a pending request', () => {
  const h = new Handoff();
  h.request('wall');
  assert.throws(() => { h.current = 'xr'; }, TypeError);
  assert.throws(() => { h.xrOnline = false; }, TypeError);
  assert.throws(() => { h.pending = null; }, TypeError);
  assert.throws(() => { h.pending.target = 'xr'; }, TypeError);
});

test('late replies cannot commit or cancel a retry to the same target', () => {
  const h = new Handoff();
  const first = h.request('xr');
  assert.equal(h.cancel(first), true);
  const retry = h.request('xr');
  assert.notEqual(retry, first);
  assert.equal(h.acknowledge(first), false);
  assert.equal(h.cancel(first), false);
  assert.equal(h.current, 'desk');
  assert.equal(h.acknowledge(retry), true);
  assert.equal(h.current, 'xr');
});

test('headset loss before acknowledgement leaves the source in control', () => {
  const h = new Handoff();
  h.acknowledge(h.request('wall'));
  const id = h.request('xr');
  assert.equal(h.setHeadsetOnline(false), true);
  assert.equal(h.setHeadsetOnline(false), false);
  assert.equal(h.xrOnline, false);
  assert.equal(h.pending, null);
  assert.equal(h.request('xr'), null);
  assert.equal(h.setHeadsetOnline(true), true);
  assert.equal(h.acknowledge(id), false);
  assert.equal(h.current, 'wall');
});

test('headset loss after acknowledgement restores the desk, even mid-transfer', () => {
  for (const target of [null, 'wall', 'desk']) {
    const h = new Handoff();
    h.acknowledge(h.request('xr'));
    const id = target && h.request(target);
    h.setHeadsetOnline(false);
    assert.equal(h.current, 'desk');
    assert.equal(h.pending, null);
    h.setHeadsetOnline(true);
    assert.equal(h.acknowledge(id), false);
    assert.equal(h.current, 'desk');
  }
});

test('desk and wall can trade ownership independently of headset connectivity', () => {
  const h = new Handoff();
  const out = h.request('wall');
  h.setHeadsetOnline(false);
  assert.equal(h.acknowledge(out), true);
  assert.equal(h.current, 'wall');
  const back = h.request('desk');
  h.setHeadsetOnline(true);
  assert.equal(h.acknowledge(back), true);
  assert.equal(h.current, 'desk');
});
