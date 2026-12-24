// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Installs a firmware package on an FM-1 over Web MIDI. Cut down from M-VAVE's sdk/WebUpdate.js (fm1_open 4c7496d):
// the same protocol, checks and order of steps, with only the firmware update kept and its messages in English.
//
// The device asks for the package's bytes and this answers. First the running firmware reads the update loader out of
// the package and restarts into it; then the loader reads the whole package, writes it and restarts into the new
// firmware. Once the loader runs, an update cut short can be finished by connecting again.

const check = (ok, text, code) => { if (!ok) throw Object.assign(new Error(text), code ? { code } : {}); };
const sleep = ms => new Promise(resolve => setTimeout(resolve, ms));
const hex = bytes => Array.from(bytes, x => x.toString(16).padStart(2, "0")).join("");
const le = (p, at, n) => { let v = 0; for (let i = 0; i < n; i++) v += p[at + i] * 2 ** (i * 8); return v; };
const ascii = p => String.fromCharCode(...p).replace(/\0.*$/s, "");
const sha256 = async bytes => hex(new Uint8Array(await crypto.subtle.digest("SHA-256", bytes)));

const VENDOR_LOADER = "ef1f2db89b011fa53e71df363f0122de0ea896618c53fb53e8da676322004541";
const LOADER_IDENTITY = "ota-FM-1_015";                 // what M-VAVE's update loader calls itself
const ID = 17, READ = 48, CAPABILITY = 49, ANNOUNCE = 50;
const START = [0xF0, 0x22, 0x24, 0x35, 0x7F, 0xF7];
const LOADER_READY = 0xE0000000, WRITTEN = 0xF0000000;

// ------------------------------------------------------------------ the package ---

function crc16(bytes) {
  let c = 0;
  for (const b of bytes) {
    c ^= b << 8;
    for (let k = 0; k < 8; k++) c = c & 0x8000 ? ((c << 1) ^ 0x1021) & 0xFFFF : (c << 1) & 0xFFFF;
  }
  return c;
}

function decode(bytes) {
  const p = Uint8Array.from(bytes);
  let k = 0xFFFF;
  for (let i = 0; i < p.length; i++) { p[i] ^= k & 255; k = ((k << 1) ^ (k & 0x8000 ? 0x1021 : 0)) & 0xFFFF; }
  return p;
}

// The package's identity, and the image the device reads: the package without its 20 identity bytes.
export function inspectPackage(bytes) {
  const bad = "The firmware file is damaged. Reload this page and try again.";
  check(bytes.length >= 1024 && bytes.length <= 2097152, bad);
  const image = new Uint8Array(bytes.length - 20);
  let product = "";
  for (let i = 0; i < 20; i++) {
    image.set(bytes.subarray(i * 48, i * 48 + 47), i * 47);
    const marker = bytes[i * 48 + 47];
    if (marker !== 125) product += String.fromCharCode((marker - i - 1) & 255);
  }
  image.set(bytes.subarray(960), 940);
  const head = decode(image.subarray(0, 64)), count = le(head, 8, 2);
  check(le(head, 0, 2) === crc16(head.subarray(2)) && le(head, 4, 4) === image.length, bad);
  check(ascii(head.subarray(16, 32)) === "AC791N" && count > 0 && count <= 12, bad);
  const table = image.subarray(64, 64 + count * 80);
  check(crc16(table) === le(head, 2, 2), bad);
  const files = [];
  for (let i = 0; i < count; i++) {
    const e = decode(table.subarray(i * 80, i * 80 + 80));
    const offset = le(e, 8, 4), size = le(e, 12, 4);
    check(offset >= 64 + count * 80 && offset + size <= image.length, bad);
    const data = image.subarray(offset, offset + size);
    check(crc16(data) === le(e, 4, 2), bad);
    files.push({ type: le(e, 0, 2), data });
  }
  const flash = files.filter(f => f.type === 0), loader = files.filter(f => f.type === 100);
  check(flash.length === 1 && loader.length === 1 && loader[0].data.length > 0 && loader[0].data.length < 32768, bad);
  return { product, image, loader: loader[0].data };
}

// meta: firmware.json. Returns it with the package's image, once everything about the package is as it says.
export async function preparePackage(meta, bytes) {
  const bad = "The firmware file does not match this page. Reload the page and try again.";
  check(bytes.length === meta.bytes && await sha256(bytes) === meta.sha256, bad);
  const pkg = inspectPackage(bytes);
  check(pkg.product === meta.product && await sha256(pkg.loader) === VENDOR_LOADER, bad);
  return { ...meta, image: pkg.image };
}

// ---------------------------------------------------------------- the messages ---

export function pack7(bytes) {
  const out = [];
  let bits = 0, value = 0;
  for (const b of bytes) {
    value |= b << bits; bits += 8;
    while (bits >= 7) { out.push(value & 127); value >>>= 7; bits -= 7; }
  }
  if (bits) out.push(value & 127);
  return out;
}

export function frame(command, payload = []) {
  let sum = 0;
  for (const b of payload) sum = (sum + b) & 255;
  return Uint8Array.from([0xF0, ...pack7([0, 0x59, command, payload.length & 255, payload.length >> 8, 0, ...payload,
    ~sum & 255]), 0xF7]);
}

export function parse(bytes) {
  if (!bytes || bytes.length < 10 || bytes.length > 608 || bytes[0] !== 0xF0 || bytes[bytes.length - 1] !== 0xF7) return null;
  const raw = [];
  let bits = 0, value = 0;
  for (let i = 1; i < bytes.length - 1; i++) {
    if (bytes[i] > 127) return null;
    value |= bytes[i] << bits; bits += 7;
    if (bits >= 8) { raw.push(value & 255); value >>>= 8; bits -= 8; }
  }
  if (bits >= 7 || value !== 0 || raw.length < 7 || raw[0] !== 0 || raw[1] !== 0x59 || le(raw, 3, 3) !== raw.length - 7) return null;
  let sum = 0;
  for (let i = 6; i < raw.length; i++) sum = (sum + raw[i]) & 255;
  return sum === 255 ? { command: raw[2], data: Uint8Array.from(raw.slice(6, -1)) } : null;
}

async function portStep(port, step) {
  let timer, late = false;
  const work = Promise.resolve().then(() => port[step]());
  work.then(() => { if (late && step === "open") port.close().catch(() => {}); }, () => {});
  try {
    return await Promise.race([work, new Promise((_, reject) => {
      timer = setTimeout(() => {
        late = true;
        reject(new Error("The FM-1's MIDI port did not respond. Close other music programs, replug the cable and try again."));
      }, step === "open" ? 5000 : 3000);
    })]);
  } finally { clearTimeout(timer); }
}

class Link {
  constructor(input, output) {
    this.input = input; this.output = output; this.queue = []; this.wake = null; this.closed = false;
    this.receive = e => {
      const p = parse(e.data);
      if (!p || this.closed) return;
      if (this.queue.length < 64) this.queue.push(p);
      this.wake?.();
    };
    input.addEventListener("midimessage", this.receive);
  }
  get lost() { return this.closed || this.input.state === "disconnected" || this.output.state === "disconnected"; }
  send(bytes) { check(!this.lost, "The FM-1 was disconnected."); this.output.send(bytes); }
  async read(ms) {
    if (!this.queue.length && !this.lost) await new Promise(resolve => {
      const done = () => { clearTimeout(timer); this.wake = null; resolve(); };
      const timer = setTimeout(done, ms);
      this.wake = done;
    });
    return this.queue.shift() || null;
  }
  async query(command, payload = [], ms = 1500) {
    this.queue.length = 0;
    this.send(frame(command, payload));
    const until = Date.now() + ms;
    while (Date.now() < until) {
      const p = await this.read(Math.min(250, until - Date.now()));
      if (p && p.command === command) return p.data;
      check(!this.lost, "The FM-1 was disconnected.");
    }
    check(false, "The FM-1 did not answer.", "TIMEOUT");
  }
  async identity() {
    const d = await this.query(ID, [], 750);
    check(d.length === 27 && /^[\x20-\x7e]{1,27}$/.test(ascii(d)), "The device gave an answer this page does not know.");
    return ascii(d);
  }
  async close() {
    if (this.closed) return;
    this.closed = true;
    this.input.removeEventListener("midimessage", this.receive);
    this.wake?.();
    await Promise.allSettled([portStep(this.input, "close"), portStep(this.output, "close")]);
  }
}

function capability(d) {
  check(d.length === 47 && ascii(d.subarray(0, 4)) === "FMC1" && d[4] === 1 && d[5] <= 7 && le(d, 8, 2) === 512 &&
    le(d, 10, 4) === 1048576 && d[7] === 1, "The firmware on this FM-1 updates in a way this page does not know.");
  return { family: d[5], state: d[6], build: hex(d.subarray(14, 46)) };
}

// The MIDI ports that may be an FM-1: other gear is never asked. (Windows calls it USB-Midi.)
function pairs(access) {
  const like = /fm.?1|ota|sinco|usb.?midi|composite/i;
  const up = ports => [...ports.values()].filter(p => p.state === "connected");
  const outputs = up(access.outputs);
  return up(access.inputs).filter(p => like.test(p.name || "")).flatMap(input => {
    const named = outputs.filter(o => o.name === input.name);
    const found = named.length ? named : outputs.filter(o => like.test(o.name || ""));
    return found.length === 1 ? [{ input, output: found[0] }] : [];
  });
}

// ------------------------------------------------------------------ the update ---

export class Updater {
  // status(step, percent): step is "check", "loader", "write", "restart" or "done"
  constructor(access, pkg, status = () => {}, timing = {}) {
    this.access = access; this.pkg = pkg; this.status = status; this.link = null; this.mode = null;
    this.timing = { idle: 10000, writeIdle: 180000, reconnect: 40000, settle: 600, ...timing };
  }

  async discover() {
    const found = [];
    for (const { input, output } of pairs(this.access)) {
      let link;
      try {
        await portStep(input, "open");
        await portStep(output, "open");
        link = new Link(input, output);
        let identity;
        try { identity = await link.identity(); }
        catch (e) { if (e.code !== "TIMEOUT") throw e; identity = await link.identity(); }
        found.push({ link, identity });
      } catch (e) {
        this.lastError = e;
        if (link) await link.close(); else await Promise.allSettled([portStep(input, "close"), portStep(output, "close")]);
      }
    }
    if (found.length > 1) {
      await Promise.all(found.map(f => f.link.close()));
      check(false, "More than one FM-1 answered. Leave only the one to update plugged in.", "MANY");
    }
    return found[0] || null;
  }

  // What is connected: {identity, kind}, kind "resume" (an update to finish), "current", "older" (another SY1
  // build) or "other" (another firmware, which SY1 would replace).
  async connect() {
    await this.disconnect();
    this.lastError = null;
    const device = await this.discover();
    check(device, this.lastError ? "A MIDI port was found, but no FM-1 answered on it. Close other music programs and pages that use MIDI, replug the cable and connect again."
      : "No FM-1 found. Check that it is on and that the USB cable carries data, then connect again.");
    this.link = device.link; this.identity = device.identity;
    try {
      const id = this.identity;
      if (id === LOADER_IDENTITY) { this.mode = "loader"; return { identity: id, kind: "resume" }; }
      check(!/^ota-/i.test(id), "This FM-1 is in the middle of an update to another firmware (" + id + "). Finish that one with its own updater first.");
      check(/^FM-?1_/.test(id), "This device calls itself " + id + ". SY1 is only for the FM-1.");
      try {
        const cap = capability(await this.link.query(CAPABILITY));
        check(cap.state === 0, "The FM-1 is busy with another update. Turn it off and on, then connect again.");
        this.mode = "announced"; this.family = cap.family;
        if (cap.build === this.pkg.build_id) return { identity: id, kind: "current" };
      } catch (e) {
        if (e.code !== "TIMEOUT" || this.link.lost) throw e;
        this.mode = "plain";                            // M-VAVE's original firmware: updates, but does not say its build
      }
      return { identity: id, kind: id === this.pkg.product ? "older" : "other" };
    } catch (e) { await this.disconnect(); throw e; }
  }

  async disconnect() { const link = this.link; this.link = null; if (link) await link.close(); }

  async waitFor(wanted, text) {
    const end = Date.now() + this.timing.reconnect;
    while (Date.now() < end) {
      let device = null;
      try { device = await this.discover(); } catch (e) { if (e.code === "MANY") throw e; }
      if (device) {
        if (wanted(device.identity)) { this.link = device.link; this.identity = device.identity; return; }
        await device.link.close();
      }
      await sleep(this.timing.settle);
    }
    check(false, text);
  }

  // Answer the device's reads until it says it has what it needs.
  async serve(finish, idle, step) {
    const image = this.pkg.image, seen = new Uint8Array(image.length);
    const stopped = "The FM-1 stopped before the update was finished.", lost = "The FM-1 was disconnected before the update was finished.";
    const answer = (d, data) => this.link.send(frame(READ, [...d.subarray(0, 8), ...data]));
    const done = Array.from("success\0", c => c.charCodeAt(0));
    let last = Date.now(), total = 0;
    for (;;) {
      const p = await this.link.read(250);
      if (!p) { check(!this.link.lost, lost); check(Date.now() - last < idle, stopped); continue; }
      if (p.command !== READ || p.data.length !== 8) continue;
      const d = p.data, at = le(d, 1, 4), n = le(d, 5, 3);
      if (at === LOADER_READY || at === WRITTEN) {
        check(at === finish && n === 8, stopped);
        answer(d, done);
        const end = Date.now() + this.timing.settle;    // it may ask again before it goes
        while (Date.now() < end && !this.link.lost) {
          const again = await this.link.read(Math.min(100, end - Date.now()));
          if (again && again.command === READ && again.data.length === 8 && le(again.data, 1, 4) === finish) answer(again.data, done);
        }
        return;
      }
      check(n > 0 && n <= 512 && at + n <= image.length, "The FM-1 asked for data outside the firmware file.");
      last = Date.now();
      answer(d, image.subarray(at, at + n));
      for (let i = at; i < at + n; i++) if (!seen[i]) { seen[i] = 1; total++; }
      this.status(step, Math.min(99, Math.floor(total / image.length * 100)));
    }
  }

  async install() {
    check(this.link && this.mode, "Connect the FM-1 first.");
    this.writing = this.mode === "loader";              // from here on, connect again to finish
    try {
      check(await this.link.identity() === this.identity, "The FM-1 changed since it was connected. Connect again.");
      if (this.mode !== "loader") {
        if (this.mode === "announced") {
          const n = this.pkg.image.length, build = this.pkg.build_id.match(/../g).map(s => parseInt(s, 16));
          const ok = await this.link.query(ANNOUNCE, [1, this.family, n & 255, (n >>> 8) & 255, (n >>> 16) & 255, n >>> 24, ...build]);
          check(ok.length === 1 && ok[0] === 0, "The FM-1 refused this firmware.");
        }
        this.status("check", 0);
        this.link.send(START);
        await this.serve(LOADER_READY, this.timing.idle, "check");
        this.writing = true;
        await this.disconnect();
        this.status("loader", 0);
        const plain = this.mode === "plain";
        await this.waitFor(id => id === LOADER_IDENTITY || (plain && /^ota-/i.test(id)), "The FM-1 did not come back in update mode.");
      }
      this.status("write", 0);
      this.link.send(START);
      await this.serve(WRITTEN, this.timing.writeIdle, "write");
      await this.disconnect();
      this.status("restart", 100);
      await this.waitFor(id => id === this.pkg.product, "The FM-1 did not come back with SY1.");
      const now = capability(await this.link.query(CAPABILITY));
      check(now.build === this.pkg.build_id, "The FM-1 restarted, but not with this version.");
      this.writing = false;
      this.status("done", 100);
    } finally { await this.disconnect(); this.mode = null; }
  }
}
