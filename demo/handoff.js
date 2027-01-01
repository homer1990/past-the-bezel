// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

'use strict';

class Handoff {
  #current = 'desk';
  #pending = null;
  #xrOnline = true;
  #nextId = 1;

  get current() { return this.#current; }
  get pending() { return this.#pending; }
  get xrOnline() { return this.#xrOnline; }

  request(target) {
    if (this.#pending || target === this.#current) return null;
    if (!['desk', 'xr', 'wall'].includes(target)) return null;
    if (target === 'xr' && !this.#xrOnline) return null;

    // Keep ownership and input together until the receiver confirms readiness.
    const id = this.#nextId++;
    this.#pending = Object.freeze({ id, target });
    return id;
  }

  acknowledge(id) {
    if (!this.#pending || this.#pending.id !== id) return false;
    this.#current = this.#pending.target;
    this.#pending = null;
    return true;
  }

  cancel(id) {
    if (!this.#pending || this.#pending.id !== id) return false;
    this.#pending = null;
    return true;
  }

  setHeadsetOnline(online) {
    if (typeof online !== 'boolean' || online === this.#xrOnline) return false;
    this.#xrOnline = online;
    if (!online && (this.#current === 'xr' || this.#pending?.target === 'xr')) {
      this.#pending = null;
      if (this.#current === 'xr') this.#current = 'desk';
    }
    return true;
  }
}

if (typeof module !== 'undefined' && module.exports) module.exports = Handoff;
