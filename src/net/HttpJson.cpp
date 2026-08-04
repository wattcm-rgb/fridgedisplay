#include "HttpJson.h"

#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include "config/settings.h"

namespace http_json {

namespace {
// NVS namespace for cached payloads. Preferences namespace names are capped
// at 15 chars.
constexpr const char *CACHE_NAMESPACE = "fridge_cache";
}  // namespace

FetchResult fetchJson(const char *url, JsonDocument &doc, const char *bearerToken,
                       int *httpStatusOut) {
  if (WiFi.status() != WL_CONNECTED) return FetchResult::NETWORK_ERROR;

  WiFiClientSecure client;
  // No certificate validation: bundling/updating root CAs for three
  // different hosts is a lot of ongoing maintenance for a fridge display.
  // Traffic is still encrypted, just not pinned. Acceptable tradeoff here;
  // revisit with a CA bundle if that ever matters for this project.
  client.setInsecure();

  HTTPClient http;
  http.setConnectTimeout(settings::HTTP_TIMEOUT_MS);
  http.setTimeout(settings::HTTP_TIMEOUT_MS);

  if (!http.begin(client, url)) return FetchResult::NETWORK_ERROR;
  if (bearerToken) {
    http.addHeader("Authorization", String("Bearer ") + bearerToken);
  }

  int status = http.GET();
  if (httpStatusOut) *httpStatusOut = status;

  if (status <= 0) {
    http.end();
    return FetchResult::NETWORK_ERROR;
  }
  if (status < 200 || status >= 300) {
    http.end();
    return FetchResult::HTTP_ERROR;
  }

  // Streams straight from the socket into the JsonDocument — the response
  // body is never held as a whole String here.
  DeserializationError err = deserializeJson(doc, http.getStream());
  http.end();
  return err ? FetchResult::PARSE_ERROR : FetchResult::OK;
}

FetchResult fetchJsonAndCache(const char *url, const char *cacheKey, JsonDocument &doc,
                               const char *bearerToken) {
  FetchResult result = fetchJson(url, doc, bearerToken);
  if (result == FetchResult::OK) saveToCache(cacheKey, doc);
  return result;
}

void saveToCache(const char *cacheKey, JsonDocument &doc) {
  String serialized;
  serializeJson(doc, serialized);

  Preferences prefs;
  if (prefs.begin(CACHE_NAMESPACE, false)) {
    prefs.putString(cacheKey, serialized);
    prefs.end();
  }
}

bool loadCached(const char *cacheKey, JsonDocument &doc) {
  Preferences prefs;
  if (!prefs.begin(CACHE_NAMESPACE, true)) return false;
  String raw = prefs.getString(cacheKey, "");
  prefs.end();
  if (raw.length() == 0) return false;
  return deserializeJson(doc, raw) == DeserializationError::Ok;
}

const char *toString(FetchResult result) {
  switch (result) {
    case FetchResult::OK: return "ok";
    case FetchResult::NETWORK_ERROR: return "network error";
    case FetchResult::HTTP_ERROR: return "HTTP error";
    case FetchResult::PARSE_ERROR: return "parse error";
  }
  return "unknown";
}

}  // namespace http_json
