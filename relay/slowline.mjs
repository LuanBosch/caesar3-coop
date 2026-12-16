// A slow line for the tests: passes connections on to a relay on this computer, a set number of bytes
// per second in each direction and no faster. A city of 200 KB then takes many seconds to go through,
// as it does on a poor connection, and the game must not take that for a dead connection.
//
//     node relay/slowline.mjs LISTEN_PORT RELAY_PORT BYTES_PER_SECOND [DEAD_FROM_SECONDS DEAD_FOR_SECONDS]
//     augustus --coop-relay-url ws://127.0.0.1:LISTEN_PORT ...
//
// With the last two numbers the line also dies for a while, counted from the first connection: every
// connection that exists then, or is made while the line is dead, stops passing anything on and is
// never closed, so that neither end is told. Connections made after that work again. That is what a
// home network does when it drops out for some seconds.
import net from "node:net";

const [listenPort, relayPort, bytesPerSecond, deadFrom, deadFor] = process.argv.slice(2).map(Number);
const connections = new Set();
let lineIsDead = false;
let outagePlanned = false;
if (!listenPort || !relayPort || !bytesPerSecond) {
  console.log("use: node relay/slowline.mjs LISTEN_PORT RELAY_PORT BYTES_PER_SECOND");
  process.exit(1);
}

const STEP_MS = 50;
const HOLD_BYTES = 16 * 1024; // more than this waiting: the sender is made to wait too

function pump(from, to, connection) {
  const waiting = [];
  let held = 0;
  let timer = null;
  const step = () => {
    if (connection.dead) {
      waiting.length = 0;
      clearInterval(timer);
      timer = null;
      return;
    }
    let allowance = Math.max(1, Math.floor((bytesPerSecond * STEP_MS) / 1000));
    while (allowance > 0 && waiting.length) {
      const chunk = waiting[0];
      const piece = chunk.subarray(0, allowance);
      if (piece.length === chunk.length) {
        waiting.shift();
      } else {
        waiting[0] = chunk.subarray(piece.length);
      }
      allowance -= piece.length;
      held -= piece.length;
      if (!to.destroyed) {
        to.write(piece);
      }
    }
    if (held < HOLD_BYTES && from.isPaused()) {
      from.resume();
    }
    if (!waiting.length) {
      clearInterval(timer);
      timer = null;
      if (from.destroyed && !to.destroyed) {
        to.end();
      }
    }
  };
  from.on("data", (data) => {
    if (connection.dead) {
      return; // lost on the way
    }
    waiting.push(data);
    held += data.length;
    if (held >= HOLD_BYTES) {
      from.pause();
    }
    if (!timer) {
      timer = setInterval(step, STEP_MS);
    }
  });
  from.on("close", () => {
    if (!connection.dead && !waiting.length && !to.destroyed) {
      to.end();
    }
  });
  from.on("error", () => {
    if (!connection.dead) {
      to.destroy();
    }
  });
}

net
  .createServer((near) => {
    const far = net.connect(relayPort, "127.0.0.1");
    const connection = { dead: lineIsDead };
    connections.add(connection);
    near.on("error", () => {});
    far.on("error", () => {});
    pump(near, far, connection);
    pump(far, near, connection);
    if (deadFrom && deadFor && !outagePlanned) {
      outagePlanned = true;
      setTimeout(() => {
        lineIsDead = true;
        for (const c of connections) {
          c.dead = true;
        }
        console.log(`the line is dead (${connections.size} connections with it)`);
      }, deadFrom * 1000);
      setTimeout(() => {
        lineIsDead = false;
        console.log("the line works again for new connections");
      }, (deadFrom + deadFor) * 1000);
    }
  })
  .listen(listenPort, "127.0.0.1", () => {
    console.log(`slow line on port ${listenPort} to port ${relayPort}: ${bytesPerSecond} bytes per second each way`);
  });
