# OpenSky relay

A tiny Cloudflare Worker that proxies OpenSky's `/api/states/all` for the
fridge display firmware.

**Why this exists**: the ESP32's TLS client gets its connection killed
immediately after a successful handshake when talking to
`opensky-network.org` directly — 100% reproducible, including after an
immediate retry with a fresh connection, while the same device talks to
`auth.opensky-network.org` (a different host) without any trouble. That
pattern matches CDN/WAF bot-protection rejecting an embedded TLS client's
fingerprint post-handshake — not something fixable with more firmware-side
retry logic. This Worker does the real fetch from Cloudflare's own
infrastructure (a normal, unblocked TLS client) instead, and the device
talks to this Worker rather than OpenSky directly.

## Deploy

```
cd cloudflare-relay
npm install
npx wrangler login
```

Set the three secrets:

```
npx wrangler secret put OPENSKY_CLIENT_ID
npx wrangler secret put OPENSKY_CLIENT_SECRET
npx wrangler secret put RELAY_KEY
```

`OPENSKY_CLIENT_ID`/`OPENSKY_CLIENT_SECRET` are the same OpenSky API Client
credentials the firmware used to hold directly (Account → API Client on
opensky-network.org) — move them here, the device no longer needs them at
all.

`RELAY_KEY` is one you make up yourself (any random string — e.g.
`openssl rand -hex 32`). It's a shared secret the device sends on every
request so nobody else who finds the public Worker URL can burn your
OpenSky credit quota.

```
npx wrangler deploy
```

Note the deployed URL it prints — something like
`https://fridgedisplay-opensky-relay.<your-subdomain>.workers.dev`. Put
that plus your `RELAY_KEY` into the firmware's `src/config/secrets.h` as
`OPENSKY_RELAY_BASE_URL` and `OPENSKY_RELAY_KEY`.

## Endpoint

```
GET /states?lamin=..&lomin=..&lamax=..&lomax=..
Header: X-Relay-Key: <your RELAY_KEY>
```

Returns OpenSky's `/api/states/all` response verbatim (same shape, same
status codes) for that bounding box.
