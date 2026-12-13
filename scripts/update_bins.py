#!/usr/bin/env python3
"""Refresh bins.json from East Dunbartonshire Council's collection page.

The council page gives only the NEXT date for each bin. Later dates are
projected from it at the usual interval, and corrected on each daily run.
Any problem raises, so the existing bins.json is left as it is.

Page format as in robbrad/UKBinCollectionData (MIT).
Needs the BIN_UPRN environment variable.
"""
import json
import os
import urllib.request
from datetime import date, datetime, timedelta
from html.parser import HTMLParser
from zoneinfo import ZoneInfo

URL = ("https://www.eastdunbarton.gov.uk/services/a-z-of-services/"
       "bins-waste-and-recycling/bins-and-recycling/collections/?uprn=")

# council name -> (our key, days between collections)
BINS = {
    "food caddy": ("food", 7),
    "grey bin": ("grey", 21),
    "blue bin": ("blue", 14),
    "brown bin": ("orange", 14),
    "green bin": ("green", 14),
}
PROJECT = 6  # dates kept per bin; small enough for the ESP32's cache


class BinTable(HTMLParser):
    """Collects (bin name, date text) from <table class="bin-table">."""

    def __init__(self):
        super().__init__()
        self.rows = []
        self.in_table = self.in_span = False
        self.cells = 0
        self.name = self.when = ""

    def handle_starttag(self, tag, attrs):
        if tag == "table" and "bin-table" in (dict(attrs).get("class") or ""):
            self.in_table = True
        elif self.in_table and tag == "tr":
            self.cells, self.name, self.when = 0, "", ""
        elif self.in_table and tag == "td":
            self.cells += 1
        elif self.in_table and tag == "span":
            self.in_span = True

    def handle_endtag(self, tag):
        if tag == "table":
            self.in_table = False
        elif tag == "span":
            self.in_span = False
        elif self.in_table and tag == "tr" and self.name.strip():
            self.rows.append((self.name.strip().lower(), self.when.strip()))

    def handle_data(self, data):
        if self.in_table and self.cells == 1:
            self.name += data
        elif self.in_table and self.in_span:
            self.when += data


def next_dates(html, today):
    parser = BinTable()
    parser.feed(html)
    found = {}
    for name, when in parser.rows:
        if name not in BINS:
            raise ValueError(f"Unknown bin on council page: {name!r}")
        day = datetime.strptime(when, "%A, %d %B %Y").date()
        if not today <= day <= today + timedelta(days=366):
            raise ValueError(f"Implausible date for {name}: {day}")
        found[BINS[name][0]] = day
    missing = {key for key, _ in BINS.values()} - found.keys()
    if missing:
        raise ValueError(f"Bins missing from council page: {sorted(missing)}")
    return found


def build(found, old, today):
    collections = []
    for key, every in BINS.values():
        first = found[key]
        dates = {first + timedelta(days=every * i) for i in range(PROJECT)}
        if key == "green":  # garden permit runs March to November
            dates = {d for d in dates if d == first or 3 <= d.month <= 11}
        # The council may roll on to the next date during collection day.
        if any(c["bin"] == key and c["date"] == today.isoformat()
               for c in old["collections"]):
            dates.add(today)
        collections += [{"date": d.isoformat(), "bin": key} for d in sorted(dates)]
    if collections == old["collections"]:
        return old
    return {**old, "updated": today.isoformat(), "collections": collections}


def main():
    uprn = os.environ["BIN_UPRN"].strip()
    if not uprn.isdigit():
        raise ValueError("BIN_UPRN must be digits only")
    today = datetime.now(ZoneInfo("Europe/London")).date()
    request = urllib.request.Request(URL + uprn, headers={"User-Agent": "Mozilla/5.0 (home bin calendar)"})
    with urllib.request.urlopen(request, timeout=30) as response:
        html = response.read().decode("utf-8", "replace")
    with open("bins.json") as f:
        old = json.load(f)
    new = build(next_dates(html, today), old, today)
    if new is old:
        print("No change")
        return
    with open("bins.json", "w") as f:
        json.dump(new, f, separators=(",", ":"))
        f.write("\n")
    print("bins.json updated")


if __name__ == "__main__":
    main()
