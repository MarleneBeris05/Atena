#pragma once

#include <Adafruit_GFX.h>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "AtenaFont.h"
#include "AtenaText.h"

namespace AtenaUi {
constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3);
}

constexpr uint16_t background = rgb(16, 12, 23);
constexpr uint16_t surface = rgb(31, 24, 44);
constexpr uint16_t border = rgb(68, 54, 90);
constexpr uint16_t accent = rgb(196, 150, 255);
constexpr uint16_t accentSurface = rgb(55, 34, 78);
constexpr uint16_t foreground = rgb(249, 244, 255);
constexpr uint16_t secondary = rgb(189, 174, 209);
constexpr uint16_t rest = rgb(165, 156, 255);
constexpr uint16_t warning = rgb(255, 196, 111);

struct Utf8 {
  const unsigned char* text;
  int read() { return *text ? *text++ : -1; }
};

struct Font {
  const uint8_t* pixels;
  const AtenaFont::Glyph* glyphs;
  int baseline, lineHeight;

  const AtenaFont::Glyph& glyph(uint32_t point) const {
    if (point >= 32 && point <= 126) return glyphs[point - 32];
    if (point >= 160 && point <= 255) return glyphs[95 + point - 160];
    constexpr uint32_t extras[] = {0x2013, 0x2014, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2026};
    for (unsigned i = 0; i < sizeof(extras) / sizeof(extras[0]); ++i) {
      if (point == extras[i]) return glyphs[191 + i];
    }
    return glyphs['?' - 32];
  }
};

constexpr Font fonts[] = {
  {AtenaFont::pixels11, AtenaFont::glyphs11, 9, 12},
  {AtenaFont::pixels18, AtenaFont::glyphs18, 15, 20},
  {AtenaFont::pixels28, AtenaFont::glyphs28, 23, 30},
};

inline uint16_t blend(uint16_t back, uint16_t color, int alpha) {
  const int inverse = 3 - alpha;
  const int red = ((back >> 11) * inverse + (color >> 11) * alpha + 1) / 3;
  const int green = (((back >> 5) & 63) * inverse + ((color >> 5) & 63) * alpha + 1) / 3;
  const int blue = ((back & 31) * inverse + (color & 31) * alpha + 1) / 3;
  return (red << 11) | (green << 5) | blue;
}

inline void glyph(Adafruit_GFX& screen, const Font& font, const AtenaFont::Glyph& letter, int x, int y,
                  const uint16_t (&shades)[4]) {
  const uint8_t* data = font.pixels + letter.offset;
  x += letter.left;
  y += font.baseline + letter.top;
  for (int row = 0; row < letter.height; ++row) {
    int col = 0;
    while (col < letter.width) {
      const int first = col;
      const int pixel = row * letter.width + col;
      const int alpha = (data[pixel / 4] >> (6 - 2 * (pixel % 4))) & 3;
      for (++col; col < letter.width; ++col) {
        const int next = row * letter.width + col;
        if (((data[next / 4] >> (6 - 2 * (next % 4))) & 3) != alpha) break;
      }
      if (alpha) screen.writeFastHLine(x + first, y + row, col - first, shades[alpha]);
    }
  }
}

inline void drawLine(Adafruit_GFX& screen, const Font& font, const AtenaFont::Glyph* const* letters,
                     int length, int x, int y, uint16_t color, uint16_t back) {
  const uint16_t shades[] = {back, blend(back, color, 1), blend(back, color, 2), color};
  screen.startWrite();
  for (int i = 0; i < length; ++i) {
    glyph(screen, font, *letters[i], x, y, shades);
    x += letters[i]->advance;
  }
  screen.endWrite();
}

template <size_t columns>
void pageRow(Adafruit_GFX& screen, const uint32_t (&points)[columns], int x, int y, int width) {
  const AtenaFont::Glyph* letters[columns];
  int length = 0;
  int used = 0;
  while (length < columns && points[length]) {
    letters[length] = &fonts[1].glyph(points[length]);
    used += letters[length++]->advance;
  }
  const Font& font = used <= width ? fonts[1] : fonts[0];
  if (used > width) {
    for (int i = 0; i < length; ++i) letters[i] = &font.glyph(points[i]);
    y += 3;
  }
  drawLine(screen, font, letters, length, x, y, foreground, background);
}

inline void text(Adafruit_GFX& screen, const char* value, int x, int y, int width, int scale,
                 uint16_t color, int rows = 1, bool centered = false, uint16_t back = background) {
  const Font& font = fonts[scale - 1];
  Utf8 input{reinterpret_cast<const unsigned char*>(value)};
  constexpr int capacity = 84;
  const AtenaFont::Glyph* line[capacity];
  for (int row = 0; row < rows && *input.text; ++row) {
    int length = 0;
    int space = -1;
    int used = 0;
    int widthBeforeSpace = 0;
    Utf8 afterSpace = input;
    while (*input.text && *input.text != '\n' && length < capacity) {
      Utf8 next = input;
      uint32_t point;
      const int first = next.read();
      if (!readUtf8(next, first, point)) point = '?';
      const auto& letter = font.glyph(point);
      if (used + letter.advance > width) break;
      input = next;
      if (point == ' ' || point == 160) {
        space = length;
        widthBeforeSpace = used;
        afterSpace = input;
      }
      used += letter.advance;
      line[length++] = &letter;
    }
    if (*input.text == '\n') input.read();
    else if (*input.text) {
      if (row + 1 == rows) {
        const auto& ellipsis = font.glyph(0x2026);
        while (length && (used + ellipsis.advance > width || length == capacity)) {
          used -= line[--length]->advance;
        }
        if (used + ellipsis.advance <= width) {
          line[length++] = &ellipsis;
          used += ellipsis.advance;
        }
      } else if (*input.text != ' ' && space > 0) {
        length = space;
        used = widthBeforeSpace;
        input = afterSpace;
      }
      while (*input.text == ' ') input.read();
    }
    const int left = centered ? x + (width - used) / 2 : x;
    drawLine(screen, font, line, length, left, y + row * font.lineHeight, color, back);
  }
}

inline void card(Adafruit_GFX& screen, int x, int y, int width, int height,
                 uint16_t fill = surface, uint16_t outline = border) {
  screen.fillRoundRect(x, y, width, height, 8, fill);
  screen.drawRoundRect(x, y, width, height, 8, outline);
}

inline void button(Adafruit_GFX& screen, const char* label, int x, int y, int width, int height, bool selected) {
  card(screen, x, y, width, height, selected ? accent : surface, selected ? accent : border);
  text(screen, label, x + 4, y + (height - 18) / 2, width - 8, 2, selected ? background : foreground, 1, true,
       selected ? accent : surface);
}

inline void wifi(Adafruit_GFX& screen, int x, int y, bool connected) {
  const uint16_t color = connected ? accent : secondary;
  screen.drawLine(x - 8, y - 5, x - 5, y - 8, color);
  screen.drawFastHLine(x - 4, y - 9, 9, color);
  screen.drawLine(x + 5, y - 8, x + 8, y - 5, color);
  screen.drawLine(x - 5, y - 2, x - 3, y - 4, color);
  screen.drawFastHLine(x - 2, y - 5, 5, color);
  screen.drawLine(x + 3, y - 4, x + 5, y - 2, color);
  screen.fillCircle(x, y + 1, 1, color);
  if (!connected) {
    screen.drawLine(x - 8, y - 10, x + 7, y + 2, background);
    screen.drawLine(x - 9, y - 10, x + 6, y + 2, secondary);
  }
}

inline void timer(Adafruit_GFX& canvas, uint64_t remaining, uint64_t total, uint16_t color) {
  const int x = canvas.width() / 2;
  const int y = canvas.height() / 2;
  constexpr int radius = 57;
  canvas.fillScreen(background);
  canvas.fillCircle(x, y, radius + 4, border);
  canvas.fillCircle(x, y, radius - 5, background);
  const float turns = total ? static_cast<float>(remaining < total ? remaining : total) / total : 0;
  const int samples = static_cast<int>(ceilf(turns * 180));
  for (int i = 0; i < samples; ++i) {
    constexpr float step = 6.2831853f / 180;
    const float angle = i * step;
    canvas.fillCircle(x + lroundf(sinf(angle) * radius), y - lroundf(cosf(angle) * radius), 4, color);
  }
  char time[24];
  snprintf(time, sizeof(time), "%02llu:%02u", static_cast<unsigned long long>(remaining / 60),
           static_cast<unsigned>(remaining % 60));
  const size_t length = strlen(time);
  const int scale = length <= 5 ? 3 : length <= 8 ? 2 : 1;
  text(canvas, time, x - 48, y - 15, 96, scale, foreground, 1, true);
  snprintf(time, sizeof(time), "%llu min", static_cast<unsigned long long>(total / 60));
  text(canvas, time, x - 48, y + 17, 96, 1, secondary, 1, true);
}
}
