#include "Widgets.h"

#include <WiFi.h>
#include <math.h>

#include "Diagnostics.h"
#include "Theme.h"

namespace widgets {

namespace {

// WiFi glyph geometry, all relative to the apex (the dot at the bottom).
// Three arcs fanning upward from it, the way a phone status bar draws it.
constexpr int kWifiArcRadii[] = {4, 8, 12};
constexpr int kWifiArcThickness = 2;
constexpr float kWifiHalfAngleRad = 0.785398f;  // 45 degrees either side of vertical

// Draws one arc of the fan as a short polyline. TFT_eSPI does ship a
// drawArc(), but its angle convention — and its behaviour when the sweep
// crosses 0 degrees, which an upward-facing fan does — has moved between
// library versions. Computing the points here is a few lines and behaves
// identically on any version, which matters more than the pixel or two of
// smoothing drawArc() would add at this size.
void drawFanArc(TFT_eSPI &tft, int cx, int apexY, int radius, uint16_t color) {
  constexpr int kSteps = 16;  // ~1.3px per segment at the outer radius
  for (int t = 0; t < kWifiArcThickness; t++) {
    float r = (float)(radius + t);
    int prevX = 0, prevY = 0;
    for (int i = 0; i <= kSteps; i++) {
      // Angle measured from straight up, swept left to right.
      float a = -kWifiHalfAngleRad + (2.0f * kWifiHalfAngleRad * i) / kSteps;
      int x = cx + (int)lroundf(r * sinf(a));
      int y = apexY - (int)lroundf(r * cosf(a));
      if (i > 0) tft.drawLine(prevX, prevY, x, y, color);
      prevX = x;
      prevY = y;
    }
  }
}

// Thickens a line by drawing parallel copies a pixel apart. Fine for the
// steep diagonal used below; it would look thin on a near-horizontal line.
void drawThickLine(TFT_eSPI &tft, int x1, int y1, int x2, int y2, int thickness,
                    uint16_t color) {
  for (int i = 0; i < thickness; i++) tft.drawLine(x1 + i, y1, x2 + i, y2, color);
}

}  // namespace

void drawText(TFT_eSPI &tft, const char *text, int x, int y, const GFXfont *font,
              uint16_t color, uint16_t bgColor) {
  tft.setFreeFont(font);
  tft.setTextColor(color, bgColor);
  tft.setCursor(x, y);
  tft.print(text);
}

void drawFittedCenteredText(TFT_eSPI &tft, const char *text, int centerX, int y,
                             const GFXfont *preferredFont, const GFXfont *fallbackFont,
                             uint16_t color) {
  tft.setFreeFont(preferredFont);
  const GFXfont *chosen = preferredFont;
  if (tft.textWidth(text) > tft.width() - 2 * theme::MARGIN) {
    chosen = fallbackFont;
    tft.setFreeFont(chosen);
  }
  int w = tft.textWidth(text);
  tft.setTextColor(color, theme::COLOR_BG);
  tft.setCursor(centerX - w / 2, y);
  tft.print(text);
}

void drawStaleDot(TFT_eSPI &tft, int x, int y) {
  tft.fillCircle(x, y, 4, theme::COLOR_STALE_DOT);
}

void drawWifiIcon(TFT_eSPI &tft, int centerX, int apexY, bool connected) {
  // Connected: the full glyph in the normal text colour. Disconnected: the
  // same glyph dimmed, with a slash cut through it. Amber rather than red,
  // to match the stale dot's existing "degraded" meaning — theme::COLOR_ERROR
  // is deliberately reserved for harder failures than "the link is down
  // right now", which this device is expected to ride out and recover from.
  uint16_t glyph = connected ? theme::COLOR_TEXT : theme::COLOR_TEXT_DIM;

  for (size_t i = 0; i < sizeof(kWifiArcRadii) / sizeof(kWifiArcRadii[0]); i++) {
    drawFanArc(tft, centerX, apexY, kWifiArcRadii[i], glyph);
  }
  tft.fillCircle(centerX, apexY, 1, glyph);

  if (connected) return;

  // Slash runs top-left to bottom-right across the whole glyph. The wider
  // background-coloured pass underneath separates it from the arcs it
  // crosses, which is what makes it read as a slash cut through the icon
  // rather than as a fourth arc.
  //
  // The endpoints are tuned to land just inside the fan's bounding box:
  // extending further overshoots into bare background at both ends and
  // reads as a strikethrough laid on top rather than part of the icon. The
  // 2px width is a floor, not a preference — at 1px the diagonal breaks up
  // into visible dashes on this panel.
  int x1 = centerX - 7, y1 = apexY - 11;
  int x2 = centerX + 5, y2 = apexY + 1;
  drawThickLine(tft, x1 - 1, y1, x2 - 1, y2, 4, theme::COLOR_BG);
  drawThickLine(tft, x1, y1, x2, y2, 2, theme::COLOR_STALE_DOT);
}

void drawPageHeader(TFT_eSPI &tft, const char *title) {
  tft.fillRect(0, 0, tft.width(), theme::HEADER_HEIGHT, theme::COLOR_BG);
  tft.setFreeFont(theme::FONT_STATUS);
  tft.setTextColor(theme::COLOR_TEXT_DIM, theme::COLOR_BG);
  tft.setCursor(theme::MARGIN, theme::HEADER_HEIGHT - 7);
  tft.print(title);

  // Boot count / last reset reason / uptime, right-aligned just left of the
  // WiFi icon in the small built-in font. This is the only way to read that
  // information off a board running unattended on USB power with no serial
  // monitor attached — which is precisely the case where the interesting
  // failures happen. Deliberately small and dim: it's a diagnostic, not
  // something anyone reads day to day, and it should come back out once the
  // overnight behaviour is understood.
  int iconLeft = tft.width() - theme::MARGIN - 2 * WIFI_ICON_HALF_WIDTH;
  String diag = diagnostics::headerSummary();
  tft.setTextFont(1);  // 6x8 built-in; setTextFont also clears the free font
  tft.setTextColor(theme::COLOR_TEXT_DIM, theme::COLOR_BG);
  tft.setCursor(iconLeft - 6 - tft.textWidth(diag), 8);
  tft.print(diag);

  // Read straight from the WiFi stack rather than taken as a parameter, so
  // no page can render a header without the indicator or with a stale one.
  // BinsPage::render already queries WiFi.status() the same way.
  drawWifiIcon(tft, tft.width() - theme::MARGIN - WIFI_ICON_HALF_WIDTH,
                theme::HEADER_HEIGHT - 6, WiFi.status() == WL_CONNECTED);
}

String capitalize(const String &key) {
  if (key.length() == 0) return key;
  String out = key;
  out[0] = toupper(out[0]);
  return out;
}

}  // namespace widgets
