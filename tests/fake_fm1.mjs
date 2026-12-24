// SPDX-License-Identifier: GPL-3.0-only
// An FM-1's side of a firmware update, behind the Web MIDI interface: a running firmware, then the update loader, then
// the new firmware, with the USB port going away and coming back between them. Its message format is written on its
// own here (not taken from docs/updater.js), after fm1-dock's fm1_install.py, which installs on a real FM-1.
const bitsOf = (bytes, w) => bytes.flatMap(b => Array.from({ length: w }, (_, i) => (b >> i) & 1));
const from = (bits, w) => { const o = []; for (let i = 0; i < bits.length; i += w) o.push(bits.slice(i, i + w).reduce((v, b, k) => v | b << k, 0)); return o; };
const wrap = (cmd, data) => {
  const sum = data.reduce((a, b) => a + b, 0) & 255;
  return Uint8Array.from([0xF0, ...from(bitsOf([0, 0x59, cmd, data.length & 255, data.length >> 8, 0, ...data, 255 - sum], 8), 7), 0xF7]);
};
const unwrap = msg => { const bits = bitsOf([...msg].slice(1, -1), 7); return from(bits.slice(0, bits.length - bits.length % 8), 8); };
const n32 = v => [v & 255, (v >>> 8) & 255, (v >>> 16) & 255, v >>> 24];
const text = (s, n) => Array.from({ length: n }, (_, i) => i < s.length ? s.charCodeAt(i) : 0);
const unhex = s => s.match(/../g).map(x => parseInt(x, 16));

export class FakeFM1 {
  constructor({ identity, runs, image, build, name = "USB-Midi", pullAt = 0, stopEarly = false, mute = false, delay = 0 }) {
    Object.assign(this, { identity, runs, image, build, name, pullAt, stopEarly, mute, delay });
    this.product = null; this.steps = []; this.received = 0; this.open = 0; this.started = false; this.written = null;
    this.access = { inputs: new Map(), outputs: new Map() };
    this.plug();
  }
  plug() {
    const dev = this, port = type => Object.assign(new EventTarget(), {
      name: this.name, manufacturer: "", type, state: "connected", isOpen: false,
      async open() { if (this.state !== "connected") throw new Error("gone"); if (!this.isOpen) { this.isOpen = true; dev.open++; } return this; },
      async close() { if (this.isOpen) { this.isOpen = false; dev.open--; } return this; },
    });
    this.input = port("input"); this.output = port("output");
    const output = this.output;
    output.send = bytes => { if (output.state !== "connected") throw new Error("gone"); dev.received++; const b = Uint8Array.from(bytes); setTimeout(() => dev.hear(b), 0); };
    this.access.inputs.set("i", this.input); this.access.outputs.set("o", this.output);
  }
  unplug() {
    this.input.state = this.output.state = "disconnected";
    this.access.inputs.clear(); this.access.outputs.clear(); this.reading = null;
  }
  replug() { this.plug(); }
  restart(identity, runs) { this.unplug(); setTimeout(() => { this.identity = identity; this.runs = runs; this.plug(); }, 150); }
  say(cmd, data) {
    if (this.mute || this.input.state !== "connected") return;
    this.input.dispatchEvent(Object.assign(new Event("midimessage"), { data: wrap(cmd, data) }));
  }
  ask(at, n) { this.asked = { at, n }; this.say(48, [this.tag = (this.tag + 1 || 0) & 127, ...n32(at), n & 255, n >> 8, 0]); }
  hear(msg) {
    if (this.input.state !== "connected") return;
    if (msg.length === 6 && msg[1] === 0x22) { this.started = true; return this.begin(); }
    const u = unwrap(msg), cmd = u[2], d = u.slice(6, -1);
    if (u[1] !== 0x59 || (d.reduce((a, b) => a + b, 0) + u.at(-1) & 255) !== 255) throw new Error("bad message");
    if (cmd === 17) return this.say(17, text(this.identity, 27));
    if (cmd === 49 && this.runs) return this.say(49, [...text("FMC1", 4), 1, 7, 0, 1, 0, 2, 0, 0, 16, 0, ...unhex(this.runs), 0]);
    if (cmd === 50) { this.announced = d.slice(6).map(x => x.toString(16).padStart(2, "0")).join(""); return this.say(50, [0]); }
    if (cmd === 48) return this.answer(d);
  }
  begin() {
    const loader = this.identity.startsWith("ota-");
    this.reading = { loader, at: 0, end: loader ? this.image.length : 34 * 512, got: new Uint8Array(this.image.length) };
    if (loader) this.ask(0, 512); else this.ask(0, 512);
  }
  answer(d) {
    const r = this.reading, { at, n } = this.asked;
    if (!r) return;
    const where = d[1] | d[2] << 8 | d[3] << 16 | d[4] << 24, data = d.slice(8);
    if (where >>> 0 !== at || d[0] !== this.tag || data.length !== n) throw new Error("answer to another question");
    if (at >= 0xE0000000) {
      if (String.fromCharCode(...data) !== "success\0") throw new Error("no success");
      if (!r.loader) return this.restart("ota-FM-1_015", null);
      this.written = r.got;
      return this.restart("FM-1_8005171", this.build);
    }
    r.got.set(data, at); r.at = at + n;
    if (this.stopEarly && r.at > 5000) return;
    if (r.loader && this.pullAt && r.at > this.pullAt) { this.pullAt = 0; return this.unplug(); }
    const next = () => r.at < r.end ? this.ask(r.at, Math.min(512, r.end - r.at)) : this.ask(r.loader ? 0xF0000000 : 0xE0000000, 8);
    if (this.delay) setTimeout(next, this.delay); else next();
  }
}
