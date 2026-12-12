#!/bin/bash

set -e

cd "$(dirname "$0")"

READER_FONT_STYLES=("Regular" "Italic" "Bold" "BoldItalic")
NOTOSANS_FONT_SIZES=(12 14 16 18)

for size in ${NOTOSANS_FONT_SIZES[@]}; do
  for style in ${READER_FONT_STYLES[@]}; do
    font_name="notosans_${size}_$(echo $style | tr '[:upper:]' '[:lower:]')"
    font_path="../builtinFonts/source/NotoSans/NotoSans-${style}.ttf"
    output_path="../builtinFonts/${font_name}.h"
    python fontconvert.py $font_name $size $font_path --2bit --compress --pnum --zopfli > $output_path
    echo "Generated $output_path"
  done
done

# Interface text size tiers (UiTextSize.cpp): Small 7/9/11, Normal 8/10/12, Large 10/12/14.
UI_FONT_SIZES=(9 10 11 12 14)
UI_FONT_STYLES=("Regular" "Bold")

# Arabic glyphs for UI text (menus, file browser titles). The built-in fonts
# must cover the *output* of MiniBidi's do_shape() — contextual presentation
# forms — not base letters, or shaped UI text silently drops glyphs.
# Curated for firmware-size budget: core Arabic (Presentation Forms-B,
# incl. the Lam-Alef ligature forms) plus the Farsi/Urdu extra letters'
# Presentation Forms-A blocks, the few characters shaping leaves at their
# base codepoint, Arabic punctuation, and both digit sets. No harakat and
# no Sindhi/Pashto/Kurdish forms — book text gets those from SD-card fonts.
ARABIC_INTERVALS=(
  --additional-intervals 0x060C,0x060C  # Arabic comma
  --additional-intervals 0x061B,0x061B  # Arabic semicolon
  --additional-intervals 0x061F,0x061F  # Arabic question mark
  --additional-intervals 0x0621,0x0621  # hamza (non-joining, never shaped)
  --additional-intervals 0x0640,0x0640  # tatweel
  --additional-intervals 0x0654,0x0654  # Persian/Urdu ezafe hamza, Arabic hamza carriers
  --additional-intervals 0x0660,0x0669  # Arabic-Indic digits
  --additional-intervals 0x06BA,0x06BA  # noon ghunna base (initial/medial keep base cp)
  --additional-intervals 0x06D4,0x06D4  # Urdu full stop
  --additional-intervals 0x06D5,0x06D5  # ae (isolated; Kurdish/Uyghur/Ottoman) — has no presentation form
  --additional-intervals 0x06F0,0x06F9  # extended Arabic-Indic digits (Farsi/Urdu)
  --additional-intervals 0xFB56,0xFB59  # peh (Farsi)
  --additional-intervals 0xFB66,0xFB69  # tteh (Urdu)
  --additional-intervals 0xFB7A,0xFB7D  # tcheh (Farsi)
  --additional-intervals 0xFB88,0xFB95  # ddal, jeh, rreh (Urdu), keheh, gaf (Farsi/Urdu)
  --additional-intervals 0xFB9E,0xFB9F  # noon ghunna isolated/final (Urdu)
  --additional-intervals 0xFBA6,0xFBB1  # heh goal, heh doachashmee, yeh barree(+hamza) (Urdu)
  --additional-intervals 0xFBFC,0xFBFF  # farsi yeh (Farsi/Urdu)
  --additional-intervals 0xFE80,0xFEFC  # Presentation Forms-B: core Arabic + Lam-Alef
)

# Interface faces are Noto Sans, the reader's default family, so menus and book text match. Noto Sans
# covers Latin (incl. Vietnamese), Greek and Cyrillic; Hebrew and the curated Arabic forms come from the
# Noto Sans Hebrew / Arabic cuts (fontstack is ordered by descending priority). Ubuntu comes last and only
# fills the symbols the Noto cuts lack (math operators such as U+221E and U+2264).
ui_face() {
  local size=$1 style=$2
  local font_name="notoui_${size}_$(echo $style | tr '[:upper:]' '[:lower:]')"
  python fontconvert.py $font_name $size \
    ../builtinFonts/source/NotoSans/NotoSans-${style}.ttf \
    ../builtinFonts/source/NotoSansHebrew/NotoSansHebrew-${style}.ttf \
    ../builtinFonts/source/NotoSansArabic/NotoSansArabic-${style}.ttf \
    ../builtinFonts/source/Ubuntu/Ubuntu-${style}.ttf \
    --additional-intervals 0x05D0,0x05EA "${ARABIC_INTERVALS[@]}" > ../builtinFonts/${font_name}.h
  echo "Generated ../builtinFonts/${font_name}.h"
}

for size in ${UI_FONT_SIZES[@]}; do
  for style in ${UI_FONT_STYLES[@]}; do
    ui_face $size $style
  done
done
# The small slot (Small and Normal tiers) is regular only.
for size in 7 8; do
  ui_face $size Regular
done

# Digits-and-colon-only faces for the Flyleaf Home clock and Pomodoro countdown
# (--only-intervals: space, '-', 0-9 and ':'). A few KB of flash each; a full
# face at this size would be hundreds of KB.
for size in 50 42 16; do
  python fontconvert.py notoui_clock_${size}_bold ${size} ../builtinFonts/source/NotoSans/NotoSans-Bold.ttf \
    --only-intervals 0x20,0x20 --only-intervals 0x2D,0x2D --only-intervals 0x30,0x3A > ../builtinFonts/notoui_clock_${size}_bold.h
done

echo ""
echo "Running compression verification..."
python verify_compression.py ../builtinFonts/
