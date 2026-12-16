# Relay for room codes

Home routers do not let other players connect to the computer that hosts a co-op game. With a room code
the host and the joiners all connect outwards to this small relay instead. It hands the host a five-letter
code and passes the bytes of the game between the host and every joiner. It does not know the game and
keeps nothing but the code of a room while that room is open.

It is a Cloudflare Worker with one Durable Object per room. `src/index.js` describes the few messages.

    npx wrangler dev --port 8787 --var TEST_CODES:1     # a relay on this computer, for the tests
    npx wrangler deploy                                 # the relay the game uses

The game finds the relay at the address built into it (`src/multiplayer/relay.c`); `--coop-relay-url`
points it somewhere else.
