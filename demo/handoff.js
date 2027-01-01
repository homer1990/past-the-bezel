// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

'use strict';

class Handoff {
  #position = 'desk';
  #pending = null;
  #nextId = 1;
  #now = 0;
  #grace = 15;
  #deadlines = { desk: null, xr: null };

  // An offline host can leave a placeholder, but nobody owns input.
  get current() { return this.hostOnline ? this.#position : null; }
  get position() { return this.#position; }
  get pending() { return this.#pending; }
  get xrOnline() { return this.#deadlines.xr === null; }
  get hostOnline() { return this.#deadlines.desk === null; }
  get graceSeconds() { return this.#grace; }

  setGraceSeconds(seconds) {
    if (!Number.isInteger(seconds) || seconds < 3 || seconds > 60) return false;
    this.#grace = seconds; // Existing deadlines stay fixed.
    return true;
  }

  // null means online, zero means removed. The wall is always available.
  remaining(station) {
    const deadline = this.#deadlines[station];
    return deadline == null ? null : Math.max(0, Math.ceil((deadline - this.#now) / 1000));
  }

  // The caller supplies monotonic milliseconds, including before a reconnect.
  tick(now) {
    if (!Number.isFinite(now) || now <= this.#now) return false;
    const desk = this.remaining('desk');
    const xr = this.remaining('xr');
    this.#now = now;
    if (this.remaining('desk') === 0) this.#position = null;
    return desk !== this.remaining('desk') || xr !== this.remaining('xr');
  }

  request(target) {
    if (!this.hostOnline || this.#pending || target === this.current) return null;
    if (!['desk', 'xr', 'wall'].includes(target)) return null;
    if (target === 'xr' && !this.xrOnline) return null;

    // Keep ownership and input together until the receiver confirms readiness.
    const id = this.#nextId++;
    this.#pending = Object.freeze({ id, target });
    return id;
  }

  acknowledge(id) {
    if (!this.#pending || this.#pending.id !== id) return false;
    this.#position = this.#pending.target;
    this.#pending = null;
    return true;
  }

  cancel(id) {
    if (!this.#pending || this.#pending.id !== id) return false;
    this.#pending = null;
    return true;
  }

  setHeadsetOnline(online) {
    if (typeof online !== 'boolean' || online === this.xrOnline) return false;
    this.#deadlines.xr = online ? null : this.#now + this.#grace * 1000;
    if (!online && (this.#position === 'xr' || this.#pending?.target === 'xr')) {
      this.#pending = null;
      if (this.#position === 'xr') this.#position = 'desk';
    }
    return true;
  }

  setHostOnline(online) {
    if (typeof online !== 'boolean' || online === this.hostOnline) return false;
    this.#deadlines.desk = online ? null : this.#now + this.#grace * 1000;
    if (!online) this.#pending = null;
    if (online && !this.#position) this.#position = 'desk';
    return true;
  }
}

if (typeof module !== 'undefined' && module.exports) module.exports = Handoff;
