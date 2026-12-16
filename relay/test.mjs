// Checks the relay: node test.mjs ws://127.0.0.1:8787   (a relay started with TEST_CODES=1 also takes ?code=)
import http from "node:http";
import https from "node:https";
const base = process.argv[2] || "ws://127.0.0.1:8787";
let failed = 0;
const check = (name, ok, detail = "") => { console.log((ok ? "ok   " : "FAIL ") + name + (ok ? "" : "  " + detail)); if (!ok) failed++; };
const open = (path) => new Promise((resolve) => {
  const ws = new WebSocket(base + path);
  ws.binaryType = "arraybuffer";
  ws.inbox = []; ws.waiters = [];
  ws.onmessage = (m) => { const w = ws.waiters.shift(); if (w) w(m.data); else ws.inbox.push(m.data); };
  ws.onopen = () => resolve(ws);
  ws.onerror = () => resolve(null);
  ws.onclose = (e) => { ws.closed = e.code; for (const w of ws.waiters) w(null); };
});
const next = (ws, ms = 3000) => new Promise((resolve) => {
  if (ws.inbox.length) return resolve(ws.inbox.shift());
  const waiter = (d) => { clearTimeout(timer); resolve(d); };
  const timer = setTimeout(() => { ws.waiters = ws.waiters.filter((w) => w !== waiter); resolve(undefined); }, ms);
  ws.waiters.push(waiter);
});
// The answer of the relay to a websocket request that it refuses
const status = (path) => new Promise((resolve) => {
  const url = new URL(base.replace(/^ws/, "http") + path);
  const request = (url.protocol === "https:" ? https : http).request(url, { headers: { Upgrade: "websocket", Connection: "Upgrade", "Sec-WebSocket-Key": "dGhlIHNhbXBsZSBub25jZQ==", "Sec-WebSocket-Version": "13" } });
  request.on("response", (r) => { r.resume(); resolve(r.statusCode); });
  request.on("upgrade", (r, socket) => { socket.destroy(); resolve(101); });
  request.on("error", () => resolve(0));
  request.end();
});
const closedWith = async (ws, ms = 4000) => { for (let waited = 0; waited < ms && ws.closed === undefined; waited += 50) await new Promise((r) => setTimeout(r, 50)); return ws.closed; };
const bytes = (...b) => new Uint8Array(b).buffer;
const hex = (d) => d instanceof ArrayBuffer ? [...new Uint8Array(d)].join(",") : String(d);

const host = await open("/v1/host");
const room = await next(host);
const [, code, token] = /^ROOM (\S+) (\S+)$/.exec(room || "") || [];
check("the host gets a room code", /^[A-HJ-NP-Z2-9]{5}$/.test(code || ""), hex(room));
check("a wrong code is refused", await status("/v1/join/ZZZZ9") === 404);
check("a malformed code is refused", await status("/v1/join/ab") === 404);

const j1 = await open("/v1/join/" + code);
check("a joiner gets in", (await next(j1)) === "OK");
const join1 = await next(host);
check("the host hears of the joiner", /^JOIN \d+$/.test(join1 || ""), hex(join1));
const id1 = Number((join1 || "").split(" ")[1]);
const j2 = await open("/v1/join/" + code.toLowerCase());
check("a second joiner gets in with a code in small letters", (await next(j2)) === "OK");
const id2 = Number(((await next(host)) || "").split(" ")[1]);

j1.send(bytes(10, 11, 12));
check("bytes of joiner 1 reach the host with its number", hex(await next(host)) === [id1, 10, 11, 12].join(","));
host.send(bytes(id2, 7, 8));
check("bytes of the host reach joiner 2 only", hex(await next(j2)) === "7,8" && (await next(j1, 300)) === undefined);
const big = new Uint8Array(60000); big[0] = id1; big[59999] = 99;
host.send(big.buffer);
const got = await next(j1);
check("a message of 60 KB passes", got instanceof ArrayBuffer && got.byteLength === 59999 && new Uint8Array(got)[59998] === 99);

j1.close();
check("the host hears that joiner 1 left", (await next(host)) === "LEFT " + id1);
host.send("DROP " + id2);
check("the host can drop joiner 2", (await closedWith(j2)) === 4003, "closed with " + j2.closed);
check("the host hears that joiner 2 is gone", (await next(host)) === "LEFT " + id2);

const j3 = await open("/v1/join/" + code);
await next(j3); await next(host);
host.close();
check("joiners are closed when the host is gone", (await closedWith(j3)) === 4001, "closed with " + j3.closed);
check("joining while the host is away says so", await status("/v1/join/" + code) === 503);
check("a wrong token does not get the room", await status("/v1/host/" + code + "?token=nope") === 404);
const back = await open("/v1/host/" + code + "?token=" + token);
check("the host comes back to the same room", (await next(back)) === "ROOM " + code + " " + token);
const j4 = await open("/v1/join/" + code);
check("joiners get in again", (await next(j4)) === "OK" && /^JOIN/.test(await next(back)));
j4.send(bytes(1)); await next(back);
back.close(); j4.close();
console.log(failed ? failed + " checks FAILED" : "all checks passed");
setTimeout(() => process.exit(failed ? 1 : 0), 300);
