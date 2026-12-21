"""Check physical pad order, RGB565 lightness and contrast in every scale/key."""
from pathlib import Path
import subprocess
import tempfile

app = (Path(__file__).resolve().parents[1] / "main/sampler/sampler_app.cpp").read_text()


def block(start, end):
    a = app.index(start)
    return app[a:app.index(end, a)]


source = r'''
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
namespace def::pad { constexpr int pad_count = 12; }
enum class performance_page_t { melody, bass, max };
uint8_t harmony_scale, key;
uint8_t pitched_page_key(performance_page_t) { return key; }
''' + block("static constexpr uint32_t button_red =", "static constexpr uint32_t button_orange") + block(
    "static constexpr uint8_t sampler_scale_count =", "enum class chord_quality_t"
) + block("static constexpr uint32_t led_rgb(", "static constexpr uint32_t scale_rgb24(") + block(
    "struct pad_color_t {", "static constexpr const pad_color_t sample_colors"
) + block("struct pitched_palette_t {", "static void invalidate_pitched_pad_palette(") + r'''
double linear(double c) {
  return c <= .04045 ? c / 12.92 : std::pow((c + .055) / 1.055, 2.4);
}

int main() {
  for (auto page : {performance_page_t::melody, performance_page_t::bass}) {
    double min_contrast = 21;
    for (harmony_scale = 0; harmony_scale < sampler_scale_count; ++harmony_scale) {
      for (key = 0; key < 12; ++key) {
        refresh_pitched_pad_palette(page);
        double previous = 0;
        for (int i = 0; i < 12; ++i) {
          const auto& color = pitched_pad_colors[(int)page][display_order_to_pad(i)];
          const int degree = sampler_scale_notes[harmony_scale][i] % 12;
          const auto& expected = degree == 0 ? pitched_root : degree == 7 ? pitched_fifth
            : page == performance_page_t::melody ? pitched_melody : pitched_bass;
          assert(color.bg == expected.background[i] && color.bg_hi == expected.highlight);
          const auto rgb = color.bg;
          const double y = .2126 * linear((rgb >> 19) / 31.)
                         + .7152 * linear(((rgb >> 10) & 63) / 63.)
                         + .0722 * linear(((rgb >> 3) & 31) / 31.);
          const double lightness = y > .008856 ? 116 * std::cbrt(y) - 16 : 903.3 * y;
          assert(std::abs(lightness - (9 + 40. * i / 11)) < .65);
          assert(y > previous);
          previous = y;
          min_contrast = std::min(min_contrast, 1.05 / (.05 + y));
        }
      }
    }
    assert(min_contrast >= 4.5);
    printf("PASS: %s, minimum white contrast %.2f:1\n",
           page == performance_page_t::melody ? "Melody" : "Bass", min_contrast);
  }
}
'''
with tempfile.TemporaryDirectory() as tmp:
    binary = Path(tmp) / "pad_brightness"
    subprocess.run(["c++", "-std=c++17", "-x", "c++", "-", "-o", str(binary)],
                   input=source, text=True, check=True)
    subprocess.run([str(binary)], check=True)
