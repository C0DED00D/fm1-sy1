// SPDX-License-Identifier: GPL-3.0-only
// The update page's updater against a simulated FM-1:   node tests/web_update_test.mjs
import { readFileSync } from "node:fs";
import { Updater, preparePackage } from "../docs/updater.js";
import { FakeFM1 } from "./fake_fm1.mjs";

const here = p => new URL("../docs/" + p, import.meta.url);
const meta = JSON.parse(readFileSync(here("firmware.json")));
const file = new Uint8Array(readFileSync(here(meta.file)));
const pkg = await preparePackage(meta, file);
const TIMING = { idle: 700, writeIdle: 700, reconnect: 6000, settle: 60 };
let checks = 0, failed = 0;
const ok = (what, pass) => { checks++; if (!pass) failed++; console.log((pass ? "ok   " : "FAIL ") + what); };
const error = async f => { try { await f(); return ""; } catch (e) { return e.message; } };
const same = (a, b) => a && a.length === b.length && a.every((v, i) => v === b[i]);
const make = options => { const d = new FakeFM1({ image: pkg.image, build: meta.build_id, ...options }); return [d, new Updater(d.access, pkg, (s, p) => d.steps.push([s, p]), TIMING)]; };

const scenarios = {
  async older() {
    const [d, u] = make({ identity: meta.product, runs: "11".repeat(32) });
    ok("older SY1: recognised", (await u.connect()).kind === "older");
    await u.install();
    ok("older SY1: the whole image arrived, unchanged", same(d.written, pkg.image));
    ok("older SY1: the build was announced first", d.announced === meta.build_id);
    ok("older SY1: ends with done", d.steps.at(-1)[0] === "done");
    ok("older SY1: afterwards it is current", (await u.connect()).kind === "current");
    await u.disconnect();
    ok("no port left open", d.open === 0);
  },
  async stock() {
    const [d, u] = make({ identity: "FM-1_015", runs: null });
    ok("original firmware: needs the owner's agreement", (await u.connect()).kind === "other");
    await u.install();
    ok("original firmware: the whole image arrived", same(d.written, pkg.image));
  },
  async other() {
    const [d, u] = make({ identity: "FM-1_8038311", runs: "22".repeat(32) });
    const r = await u.connect();
    ok("another open firmware: needs the owner's agreement", r.kind === "other" && r.identity === "FM-1_8038311");
    await u.install();
    ok("another open firmware: the whole image arrived", same(d.written, pkg.image));
  },
  async pulled() {
    const [d, u] = make({ identity: meta.product, runs: "11".repeat(32), pullAt: 200000 });
    await u.connect();
    ok("cable pulled while writing: says so", /disconnected/.test(await error(() => u.install())) && u.writing === true);
    d.replug();
    ok("replugged: offers to finish", (await u.connect()).kind === "resume");
    await u.install();
    ok("replugged: finished", same(d.written, pkg.image) && d.identity === meta.product);
  },
  async early() {
    const [d, u] = make({ identity: meta.product, runs: "11".repeat(32), stopEarly: true });
    await u.connect();
    ok("stops before update mode: nothing written", /stopped/.test(await error(() => u.install())) && !u.writing && !d.written);
  },
  async refusals() {
    let [d, u] = make({ identity: "SMK-37 Pro_015", runs: null });
    ok("another instrument: refused", /only for the FM-1/.test(await error(() => u.connect())) && !d.started);
    [d, u] = make({ identity: "ota-FM-1_921", runs: null });
    ok("another firmware's loader: refused", /another firmware/.test(await error(() => u.connect())) && !d.started);
    [d, u] = make({ identity: meta.product, name: "Some Synth" });
    ok("other gear: never asked", /No FM-1 found/.test(await error(() => u.connect())) && d.received === 0);
    [d, u] = make({ identity: meta.product, mute: true });
    ok("no answer: explains", /no FM-1 answered/.test(await error(() => u.connect())));
    const broken = file.slice(); broken[300000] ^= 1;
    ok("damaged file: refused", /does not match/.test(await error(() => preparePackage(meta, broken))));
  },
};
await Promise.all(Object.values(scenarios).map(async f => { try { await f(); } catch (e) { ok(f.name + ": " + e.stack, false); } }));
console.log(checks + " checks, " + failed + " failed");
process.exit(failed ? 1 : 0);
