// The page's sound thread: plays the pieces the launcher sends, one after another, and says how far it has come.
//
// SPDX-License-Identifier: MIT

registerProcessor('dreamports-launcher', class extends AudioWorkletProcessor {
  constructor() {
    super();
    this.pieces = [];
    this.at = 0;
    this.played = 0;
    this.reported = 0;
    this.port.onmessage = event => this.pieces.push(event.data);
  }
  process(_, [[left, right = left]]) {
    let i = 0;
    while (i < left.length && this.pieces.length) {
      const piece = this.pieces[0], count = Math.min(left.length - i, piece.length / 2 - this.at);
      for (let n = 0; n < count; n++, i++, this.at++) { left[i] = piece[this.at * 2]; right[i] = piece[this.at * 2 + 1]; }
      if (this.at * 2 >= piece.length) { this.pieces.shift(); this.at = 0; }
    }
    if (i) {
      this.played += i;
      if (this.played - this.reported >= 384 || !this.pieces.length) {
        this.reported = this.played;
        this.port.postMessage(this.played);
      }
    }
    return true;
  }
});
