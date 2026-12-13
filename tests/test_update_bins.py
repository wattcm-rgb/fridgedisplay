import sys
import unittest
from datetime import date
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent.parent / "scripts"))
from update_bins import build, next_dates  # noqa: E402

PAGE = (Path(__file__).parent / "council_page.html").read_text()
TODAY = date(2026, 12, 13)


def dates(data, key):
    return [c["date"] for c in data["collections"] if c["bin"] == key]


class UpdateBins(unittest.TestCase):
    def test_council_dates_come_first(self):
        out = build(next_dates(PAGE, TODAY), {"collections": []}, TODAY)
        self.assertEqual(dates(out, "food")[:2], ["2026-12-16", "2026-12-23"])
        self.assertEqual(dates(out, "grey")[:2], ["2026-12-20", "2027-01-10"])
        self.assertEqual(dates(out, "green")[0], "2027-03-10")
        self.assertEqual(dates(out, "orange")[0], "2026-12-23")

    def test_keeps_todays_collection_and_colours(self):
        old = {"colours": {"food": "#000"}, "collections": [{"date": "2026-12-13", "bin": "food"}]}
        out = build(next_dates(PAGE, TODAY), old, TODAY)
        self.assertEqual(dates(out, "food")[0], "2026-12-13")
        self.assertEqual(out["colours"], old["colours"])

    def test_bad_pages_are_rejected(self):
        for page in ("", "<p>Please contact Customer Services</p>",
                     PAGE.replace("Grey bin", "Purple bin"),
                     PAGE.replace("2026", "2020")):
            with self.assertRaises(ValueError):
                next_dates(page, TODAY)


if __name__ == "__main__":
    unittest.main()
