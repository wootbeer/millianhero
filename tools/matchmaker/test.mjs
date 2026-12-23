// node tools/matchmaker/test.mjs: runs worker.js here, with stand-ins for
// Cloudflare's storage, and checks its answers. Nothing is sent anywhere.
import { readFileSync } from "node:fs";
import assert from "node:assert/strict";
const src = readFileSync(new URL("worker.js", import.meta.url), "utf8");
const m = await import("data:text/javascript;base64," + Buffer.from(src).toString("base64"));
let now = 1e12; Date.now = () => now;
function ns(Cls, env) { const o = new Map(); return { idFromName: n => n, get: n => { if (!o.has(n)) { const d = new Map();
  const st = { storage: { get: async k => structuredClone(d.get(k)), put: async (k,v) => void d.set(k, structuredClone(v)), delete: async k => d.delete(k), deleteAll: async () => d.clear(), setAlarm: async()=>{}, list: async ({prefix}) => new Map([...d].filter(([k]) => k.startsWith(prefix))) } };
  o.set(n, new Cls(st, env)); } const x = o.get(n); return { fetch: u => x.fetch(new Request(u)) }; } }; }
const env = {}; env.GAMES = ns(m.Game, env); env.LOBBIES = ns(m.Directory, env);
const call = async (q, ip) => { const r = await m.default.fetch(new Request("https://x" + q, { headers: ip ? { "cf-connecting-ip": ip } : {} }), env); return [r.status, await r.text()]; };
const list = async () => (await call("/list?v=B", "9.9.9.9"))[1].split("\n").filter(Boolean).length;
const L = "local=192.168.1.5:7777";
const host = async (ip, addr = "-", local = L) => { const [s, b] = await call(`/host?addr=${addr}&${local}&v=B&vn=0.0.1&public=1&name=${encodeURIComponent("A\t<b>\nx")}`, ip); assert.equal(s, 200); return b.split(" "); };
const later = async () => { now += 40000; assert.equal(await list(), 0); }; // no polls: dropped from the list

// One game, from hosting to closing.
const [code, token] = await host("1.2.3.4", "1.2.3.4:7777");
assert.match(code, /^[A-HJ-NP-Z2-9]{6}$/);
assert.equal(token.length, 16);
assert.deepEqual(await call("/list?v=B"), [200, `${code}\t1\tAbx`]);
assert.deepEqual(await call("/list?v=C"), [200, ""]);
assert.deepEqual(await call(`/poll?code=${code}&token=${token}`), [200, "waiting"]);
assert.equal((await call(`/poll?code=${code}&token=x`))[0], 404);
assert.equal((await call(`/close?code=${code}&token=x`))[0], 404);
assert.deepEqual(await call(`/join?code=${code}&addr=-&${L}&v=C`, "5.6.7.8"), [409, "version 0.0.1"]);
assert.deepEqual(await call(`/join?code=${code.toLowerCase()}&addr=8.8.8.8:5000&${L}&v=B`, "5.6.7.8"), [200, "1.2.3.4:7777 192.168.1.5:7777 1.2.3.4:7777"]);
assert.deepEqual(await call(`/poll?code=${code}&token=${token}&players=2`), [200, "- 192.168.1.5:7777 5.6.7.8:7777"]); // 8.8.8.8 isn't theirs
assert.equal(await list(), 0); // full
assert.deepEqual(await call(`/join?code=${code}&addr=-&${L}&v=B`, "7.7.7.7"), [409, "full"]);
assert.deepEqual(await call(`/close?code=${code}&token=${token}`), [200, "closed"]);
assert.equal((await call(`/join?code=${code}&addr=-&${L}&v=B`))[0], 404);

// Bad requests.
for (const bad of ["1.2.3:1", "1.2.3.4", "1.2.3.400:5", "1.2.3.4:0", "1.2.3.4:70000", "x"]) {
  assert.equal((await call(`/host?addr=${bad}&${L}&v=B`))[0], 400, bad);
}
assert.equal((await call(`/join?code=${encodeURIComponent("../..")}&addr=-&${L}&v=B`))[0], 404);

// New public games: three from one address or IPv6 network, whoever else is hosting.
for (let i = 0; i < 5; i++) await host("4.4.4.4");
assert.equal(await list(), 3);
await later();
for (let i = 1; i <= 8; i++) await host(`2001:db8:${i}::1`);
assert.equal(await list(), 8);
await later();
for (let i = 1; i <= 8; i++) await host(`2001:db8:99:0:${i}::1`);
await host("2001:DB8:99::7");
assert.equal(await list(), 3);
await later();

// Over IPv6 the IPv4 address can't be compared; only one a player could have is passed on.
const passed = async (addr) => { const [c] = await host("2001:db8:aa::1", addr); return (await call(`/join?code=${c}&addr=-&${L}&v=B`))[1].split(" ")[0]; };
assert.equal(await passed("5.5.5.5:40000"), "5.5.5.5:40000");
for (const bad of ["5.5.5.5:53", "127.0.0.1:40000", "10.0.0.1:40000", "169.254.1.1:40000", "224.0.0.1:40000", "255.255.255.255:40000", "0.0.0.0:40000"]) {
  assert.equal(await passed(bad), "-", bad);
}

// Codes end after 15 minutes.
const [old] = await host("6.6.6.6");
now += 15 * 60 * 1000;
assert.equal((await call(`/join?code=${old}&addr=-&${L}&v=B`))[0], 404);
console.log("matchmaker: all checks passed");
