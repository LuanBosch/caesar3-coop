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
// A host on a connection of its own making, which reads and never answers: not a goodbye either. That is
// how a connection looks to the relay when it died somewhere on the way.
const deafHost = (path) => new Promise((resolve) => {
  const url = new URL(base.replace(/^ws/, "http") + path);
  const request = (url.protocol === "https:" ? https : http).request(url, { headers: { Upgrade: "websocket", Connection: "Upgrade", "Sec-WebSocket-Key": "dGhlIHNhbXBsZSBub25jZQ==", "Sec-WebSocket-Version": "13" } });
  request.on("upgrade", (r, socket, head) => {
    let data = head;
    const look = () => {
      if (data.length >= 2 && data.length >= 2 + (data[1] & 127)) {
        socket.removeAllListeners("data");
        socket.on("data", () => {});
        resolve({ socket, text: data.subarray(2, 2 + (data[1] & 127)).toString() });
      }
    };
    socket.on("data", (d) => { data = Buffer.concat([data, d]); look(); });
    socket.on("error", () => {});
    look();
  });
  request.on("response", (r) => { r.resume(); resolve(null); });
  request.on("error", () => resolve(null));
  request.end();
});
const closedWith = async (ws, ms = 12000) => { for (let waited = 0; waited < ms && ws.closed === undefined; waited += 50) await new Promise((r) => setTimeout(r, 50)); return ws.closed; };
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

// Keeping a quiet connection alive, and telling a host that has silently gone
back.send("PING");
check("a question gets its answer", (await next(back)) === "PONG");
j4.send("PING");
check("a joiner's question gets its answer too", (await next(j4)) === "PONG");
check("the answers stay with whoever asked", (await next(back, 300)) === undefined);
{
  // The host's connection died on the way; the host noticed and comes back on a new one. Its old
  // connection never answers the relay's goodbye, and must not be taken for the host any more.
  const dead = await deafHost("/v1/host");
  const [, code2, token2] = /^ROOM (\S+) (\S+)$/.exec((dead && dead.text) || "") || [];
  check("a second room opens", !!code2, dead && dead.text);
  const fresh = await open("/v1/host/" + code2 + "?token=" + token2);
  check("its host comes back while the old connection hangs", fresh && (await next(fresh)) === "ROOM " + code2 + " " + token2);
  const j6 = await open("/v1/join/" + code2);
  check("a joiner then gets in", j6 && (await next(j6)) === "OK");
  const join6 = fresh && (await next(fresh));
  check("and the new connection of the host hears of it", /^JOIN \d+$/.test(join6 || ""), hex(join6));
  const id6 = Number((join6 || "").split(" ")[1]);
  if (j6) j6.send(bytes(42, 43));
  check("the joiner's bytes reach the new connection", fresh && hex(await next(fresh)) === [id6, 42, 43].join(","));
  if (fresh) fresh.send(bytes(id6, 9));
  check("and the host's bytes reach the joiner", j6 && hex(await next(j6)) === "9");
  const j7 = await open("/v1/join/" + code2);
  check("a second joiner gets in as well", j7 && (await next(j7)) === "OK" && /^JOIN/.test((fresh && (await next(fresh))) || ""));
  if (j6) j6.close();
  if (j7) j7.close();
  if (fresh) fresh.close();
  if (dead) dead.socket.destroy();
}
if (process.argv.includes("--slow")) {
  // The host asked once and then says nothing more, like a connection that died on the way
  console.log("     (waiting 65 s for the relay to see that the host has gone quiet)");
  await new Promise((r) => setTimeout(r, 65000));
  check("a host that stopped asking counts as away", await status("/v1/join/" + code) === 503);
  check("its joiners were sent away", (await closedWith(j4, 12000)) === 4001, "closed with " + j4.closed);
  const again = await open("/v1/host/" + code + "?token=" + token);
  check("and the host can come back to its room", again && (await next(again)) === "ROOM " + code + " " + token);
  const j5 = await open("/v1/join/" + code);
  check("after which joiners get in again", j5 && (await next(j5)) === "OK");
  if (again) again.close();
  if (j5) j5.close();
}
back.close(); j4.close();
console.log(failed ? failed + " checks FAILED" : "all checks passed");
setTimeout(() => process.exit(failed ? 1 : 0), 300);
