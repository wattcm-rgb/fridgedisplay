// Proxies OpenSky's /api/states/all for the fridge display firmware.
//
// Why this exists: the ESP32's TLS client gets its connection killed
// immediately after a successful handshake when talking to
// opensky-network.org directly ("send header failed", 100% reproducible,
// every attempt including retries) -- while the same device talks to
// auth.opensky-network.org (a different host) without any trouble. That
// pattern matches CDN/WAF bot-protection rejecting an embedded TLS client's
// fingerprint post-handshake, which isn't something firmware retry logic
// can work around. This Worker does the real fetch from Cloudflare's own
// infrastructure instead, and the device talks to this URL rather than
// OpenSky directly.

export interface Env {
  OPENSKY_CLIENT_ID: string;
  OPENSKY_CLIENT_SECRET: string;
  RELAY_KEY: string;
}

const TOKEN_URL =
  "https://auth.opensky-network.org/auth/realms/opensky-network/protocol/openid-connect/token";
const STATES_URL = "https://opensky-network.org/api/states/all";

// Cached in the isolate's module scope. A cold start just costs one extra
// token fetch -- no need for KV/Durable Object persistence for this.
let cachedToken: string | null = null;
let cachedTokenExpiresAt = 0;

async function fetchToken(env: Env): Promise<string> {
  const body = new URLSearchParams({
    grant_type: "client_credentials",
    client_id: env.OPENSKY_CLIENT_ID,
    client_secret: env.OPENSKY_CLIENT_SECRET,
  });

  const res = await fetch(TOKEN_URL, {
    method: "POST",
    headers: { "Content-Type": "application/x-www-form-urlencoded" },
    body: body.toString(),
  });

  if (!res.ok) {
    throw new Error(`token request failed: ${res.status} ${await res.text()}`);
  }

  const data = (await res.json()) as { access_token: string; expires_in?: number };
  cachedToken = data.access_token;
  const expiresIn = data.expires_in ?? 1800;
  cachedTokenExpiresAt = Date.now() + (expiresIn - 60) * 1000; // refresh a bit early
  return cachedToken;
}

async function getToken(env: Env): Promise<string> {
  if (cachedToken && Date.now() < cachedTokenExpiresAt) return cachedToken;
  return fetchToken(env);
}

async function fetchStates(url: string, token: string): Promise<Response> {
  return fetch(url, { headers: { Authorization: `Bearer ${token}` } });
}

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    const url = new URL(request.url);

    if (url.pathname === "/") {
      return new Response("ok");
    }

    if (url.pathname !== "/states") {
      return new Response("not found", { status: 404 });
    }

    if (request.headers.get("X-Relay-Key") !== env.RELAY_KEY) {
      return new Response("unauthorized", { status: 401 });
    }

    const params = new URLSearchParams();
    for (const key of ["lamin", "lomin", "lamax", "lomax"]) {
      const value = url.searchParams.get(key);
      if (value) params.set(key, value);
    }
    const statesUrl = `${STATES_URL}?${params.toString()}`;

    let token: string;
    try {
      token = await getToken(env);
    } catch (e) {
      return new Response(`relay: token error: ${e}`, { status: 502 });
    }

    let upstream = await fetchStates(statesUrl, token);
    if (upstream.status === 401) {
      // Token rejected -- force a refresh and retry once.
      cachedToken = null;
      try {
        token = await getToken(env);
      } catch (e) {
        return new Response(`relay: token refresh error: ${e}`, { status: 502 });
      }
      upstream = await fetchStates(statesUrl, token);
    }

    // Relay status/body straight through — the device already knows how to
    // interpret OpenSky's response shape and status codes.
    return new Response(upstream.body, {
      status: upstream.status,
      headers: { "Content-Type": "application/json" },
    });
  },
};
