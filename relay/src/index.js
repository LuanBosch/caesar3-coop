// Relay for the room codes of Caesar 3 Co-op.
//
// The player who hosts a game cannot be reached from the internet behind a home router. Host and joiners
// therefore all connect outwards to this relay, which hands the host a short room code and passes the
// bytes of the game between the host and every joiner. It knows nothing about the game itself.
//
//   wss://<relay>/v1/host                 the host opens a new room
//   wss://<relay>/v1/host/CODE?token=T    the host comes back to its room after a dropped connection
//   wss://<relay>/v1/join/CODE            a player joins the room
//
// To the host:   text "ROOM <code> <token>", "JOIN <n>", "LEFT <n>"; binary [n][bytes from joiner n]
// From the host: binary [n][bytes for joiner n]; text "DROP <n>" closes joiner n
// To a joiner:   text "OK"; binary [bytes from the host]
// From a joiner: binary [bytes for the host]
//
// Every connection sends the text "PING" every few seconds and gets "PONG" back. A connection can die
// on the way without either end being told (home routers and providers do that); this lets both ends
// tell: the game by the missing answer, the relay by how long ago a host last asked.
//
// One room is one Durable Object, named by its code.

import { DurableObject } from "cloudflare:workers";

const ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // no I, O, 0 or 1: they are read wrong too easily
const CODE_LENGTH = 5;
const MAX_JOINERS = 6;                  // three play; the others are connections that are being replaced
const HOST_GRACE_MS = 10 * 60 * 1000;   // how long a room waits for a host whose connection dropped
const MAX_MESSAGE_BYTES = 128 * 1024;
// A host that sends "PING" (every 3 seconds) and has neither done so nor sent anything else for this long
// is gone without a goodbye. Generous, because a host on a slow line that sends a large city says nothing
// else until the city is through; the game itself notices a dead connection within seconds and comes
// back on a new one.
const HOST_SILENT_MS = 60 * 1000;

// A connection whose other end is dead may throw when it is used: that must not stop the others
const say = (ws, message) => {
  try {
    ws.send(message);
    return true;
  } catch (e) {
    return false;
  }
};
const shut = (ws, code, reason) => {
  try {
    ws.close(code, reason);
  } catch (e) {
    // closed already
  }
};

function randomCode() {
  const bytes = crypto.getRandomValues(new Uint8Array(CODE_LENGTH));
  return Array.from(bytes, (b) => ALPHABET[b & 31]).join("");
}

function randomToken() {
  const bytes = crypto.getRandomValues(new Uint8Array(12));
  return Array.from(bytes, (b) => b.toString(16).padStart(2, "0")).join("");
}

function isCode(text) {
  return typeof text === "string" && text.length === CODE_LENGTH && [...text].every((c) => ALPHABET.includes(c));
}

function plain(text, status) {
  return new Response(text + "\n", { status, headers: { "content-type": "text/plain; charset=utf-8" } });
}

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    const parts = url.pathname.split("/").filter(Boolean);
    if (parts.length === 0) {
      return plain("Caesar 3 Co-op relay. Nothing to see here: the game connects by itself.", 200);
    }
    if (parts[0] !== "v1" || parts.length < 2 || parts.length > 3) {
      return plain("not found", 404);
    }
    if (request.headers.get("Upgrade") !== "websocket") {
      return plain("the game connects here with a websocket", 426);
    }
    const room = (code) => env.ROOM.get(env.ROOM.idFromName(code), { locationHint: "afr" });

    if (parts[1] === "host" && parts.length === 2) {
      // A new room: codes are tried until one is free
      const wanted = env.TEST_CODES === "1" ? url.searchParams.get("code") : null;
      for (let attempt = 0; attempt < 6; attempt++) {
        const code = isCode(wanted) ? wanted : randomCode();
        const response = await room(code).fetch(new Request("https://room/open/" + code, request));
        if (response.status !== 409 || isCode(wanted)) {
          return response;
        }
      }
      return plain("no free room code found, try again", 503);
    }
    const code = (parts[2] || "").toUpperCase();
    if (!isCode(code)) {
      return plain("no game with this code", 404);
    }
    if (parts[1] === "host") {
      const token = url.searchParams.get("token") || "";
      return room(code).fetch(new Request("https://room/resume/" + code + "?token=" + encodeURIComponent(token), request));
    }
    if (parts[1] === "join") {
      return room(code).fetch(new Request("https://room/join/" + code, request));
    }
    return plain("not found", 404);
  },
};

export class Room extends DurableObject {
  constructor(ctx, env) {
    super(ctx, env);
    // Answered without waking the room, so a room where nobody plays costs nothing
    this.ctx.setWebSocketAutoResponse(new WebSocketRequestResponsePair("PING", "PONG"));
  }

  // A connection that was closed from here stays listed until its other end answers the goodbye, and
  // a dead connection never does. Only those that are still open count.
  live(tag) {
    return this.ctx.getWebSockets(tag).filter((ws) => ws.readyState === 1);
  }

  // The host's connection: the newest one that was not put aside for a new one
  host() {
    const hosts = this.live("host").filter((ws) => !(ws.deserializeAttachment() || {}).replaced);
    return hosts[hosts.length - 1];
  }

  // A host whose connection died without a goodbye: it used to ask "PING" and has stopped.
  // A host of an older version of the game never asks, and cannot be judged this way.
  hostIsSilent(host) {
    const lastAsked = host && this.ctx.getWebSocketAutoResponseTimestamp(host);
    if (!lastAsked) {
      return false; // an older game, which does not ask: no way to tell
    }
    // A host that is busy sending the city does not ask meanwhile: what it sends counts as well
    const lastSign = Math.max(lastAsked.getTime(), this.hostSpokeAt || 0);
    return Date.now() - lastSign > HOST_SILENT_MS;
  }

  async noteHostGone(room) {
    room.hostLostAt = Date.now();
    await this.ctx.storage.put("room", room);
    await this.ctx.storage.setAlarm(Date.now() + HOST_GRACE_MS + 5000);
    // The joiners notice at once, and try to come back for as long as the room waits for its host
    for (const joiner of this.live("joiner")) {
      shut(joiner, 4001, "the host is gone");
    }
  }

  acceptHost(room) {
    const pair = new WebSocketPair();
    this.ctx.acceptWebSocket(pair[1], ["host"]);
    pair[1].serializeAttachment({ host: true });
    pair[1].send("ROOM " + room.code + " " + room.token);
    return new Response(null, { status: 101, webSocket: pair[0] });
  }

  async fetch(request) {
    const url = new URL(request.url);
    const [action, code] = url.pathname.split("/").filter(Boolean);
    let room = await this.ctx.storage.get("room");
    let host = this.host();
    if (room && host && this.hostIsSilent(host)) {
      // Nobody is behind this connection any more: the room waits for its host, as after a goodbye
      host.serializeAttachment({ host: true, replaced: true });
      shut(host, 4004, "the host stopped answering");
      host = undefined;
      await this.noteHostGone(room);
    }
    const waitingForHost = room && !host && Date.now() - (room.hostLostAt || 0) < HOST_GRACE_MS;

    if (action === "open") {
      if (room && (host || waitingForHost)) {
        return plain("this code is in use", 409);
      }
      // Whoever is still connected from an older room with this code goes
      for (const old of this.ctx.getWebSockets()) {
        shut(old, 4001, "the room is gone");
      }
      room = { code, token: randomToken(), nextId: 1, hostLostAt: 0 };
      await this.ctx.storage.put("room", room);
      return this.acceptHost(room);
    }

    if (action === "resume") {
      if (!room || room.token !== url.searchParams.get("token")) {
        return plain("no game with this code", 404);
      }
      if (host) {
        host.serializeAttachment({ host: true, replaced: true });
        shut(host, 4002, "replaced by a new connection of the host");
      }
      // Whoever was in the room talked to the old connection of the host: they come in again
      for (const joiner of this.live("joiner")) {
        shut(joiner, 4001, "the host came back on a new connection");
      }
      room.hostLostAt = 0;
      await this.ctx.storage.put("room", room);
      return this.acceptHost(room);
    }

    if (action === "join") {
      if (!room || (!host && !waitingForHost)) {
        return plain("no game with this code", 404);
      }
      if (!host) {
        return plain("the host of this game is not connected right now", 503);
      }
      if (this.live("joiner").length >= MAX_JOINERS) {
        return plain("this game is full", 409);
      }
      const id = room.nextId;
      room.nextId = id >= 250 ? 1 : id + 1;
      await this.ctx.storage.put("room", room);
      if (!say(host, "JOIN " + id)) {
        return plain("the host of this game is not connected right now", 503);
      }
      const pair = new WebSocketPair();
      this.ctx.acceptWebSocket(pair[1], ["joiner", "j" + id]);
      pair[1].serializeAttachment({ id });
      pair[1].send("OK");
      return new Response(null, { status: 101, webSocket: pair[0] });
    }
    return plain("not found", 404);
  }

  async webSocketMessage(ws, message) {
    const who = ws.deserializeAttachment() || {};
    if (who.host) {
      this.hostSpokeAt = Date.now();
      if (typeof message === "string") {
        const drop = /^DROP (\d+)$/.exec(message);
        if (drop) {
          for (const joiner of this.live("j" + drop[1])) {
            shut(joiner, 4003, "the host closed this connection");
          }
        }
        return;
      }
      if (message.byteLength < 2 || message.byteLength > MAX_MESSAGE_BYTES) {
        return;
      }
      const bytes = new Uint8Array(message);
      for (const joiner of this.live("j" + bytes[0])) {
        say(joiner, bytes.subarray(1));
      }
      return;
    }
    if (typeof message === "string" || !who.id || message.byteLength < 1 || message.byteLength > MAX_MESSAGE_BYTES) {
      return;
    }
    const host = this.host();
    if (host) {
      const bytes = new Uint8Array(message.byteLength + 1);
      bytes[0] = who.id;
      bytes.set(new Uint8Array(message), 1);
      say(host, bytes);
    }
  }

  async gone(ws) {
    const who = ws.deserializeAttachment() || {};
    if (who.host) {
      if (who.replaced) {
        return; // the host itself came back on a new connection
      }
      const room = await this.ctx.storage.get("room");
      if (room) {
        await this.noteHostGone(room);
      }
    } else if (who.id) {
      const host = this.host();
      if (host) {
        say(host, "LEFT " + who.id);
      }
    }
  }

  async webSocketClose(ws, code, reason, wasClean) {
    await this.gone(ws);
    try {
      ws.close(code === 1005 || code === 1006 ? 1000 : code, "bye");
    } catch (e) {
      // already closed
    }
  }

  async webSocketError(ws) {
    await this.gone(ws);
  }

  async alarm() {
    const room = await this.ctx.storage.get("room");
    if (room && !this.host() && Date.now() - (room.hostLostAt || 0) >= HOST_GRACE_MS) {
      for (const ws of this.ctx.getWebSockets()) {
        shut(ws, 4001, "the room is gone");
      }
      await this.ctx.storage.deleteAll();
    }
  }
}
