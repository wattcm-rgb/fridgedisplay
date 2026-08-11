// Shared "GET a URL, parse the JSON, optionally cache it to NVS" helper used
// by every page. Parsing streams directly from the HTTP client into the
// JsonDocument (no intermediate String of the whole body) — only the cache
// path serializes back out to a buffer, and only on success.
#pragma once

#include <ArduinoJson.h>

namespace http_json {

enum class FetchResult { OK, NETWORK_ERROR, HTTP_ERROR, PARSE_ERROR };

// bearerToken may be nullptr for unauthenticated endpoints (bins, adsbdb).
FetchResult fetchJson(const char *url, JsonDocument &doc, const char *bearerToken = nullptr,
                       int *httpStatusOut = nullptr);

// Same as fetchJson, and on success persists the raw JSON to NVS under
// cacheKey so loadCached() can restore it after a reboot with no network.
FetchResult fetchJsonAndCache(const char *url, const char *cacheKey, JsonDocument &doc,
                               const char *bearerToken = nullptr);

// Loads a previously cached payload. Returns false if nothing was cached, or
// if what's cached fails to parse.
bool loadCached(const char *cacheKey, JsonDocument &doc);

// Persists an already-built JsonDocument to NVS under cacheKey. Used by
// pages (e.g. flights) that cache an assembled view model rather than a raw
// fetch response.
void saveToCache(const char *cacheKey, JsonDocument &doc);

// Same, for a caller that has already serialized the document — lets it
// inspect the bytes first (to skip a write that wouldn't change anything)
// without paying to serialize twice. NVS is flash; every avoided write is a
// real erase cycle not spent.
void saveToCache(const char *cacheKey, const String &serialized);

const char *toString(FetchResult result);

}  // namespace http_json
