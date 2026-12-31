#!/bin/sh
# Makes ui/fonts/*.c and ui/icons.h again. Needs Node. Inter: SIL OFL 1.1. Lucide: ISC.
set -eu
cd "$(dirname "$0")/.."
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
npm install --prefix "$WORK" --no-save lv_font_conv@1.5.3 @fontsource/inter@5.3.2 lucide-static@0.577.0 sharp@0.34.5 >/dev/null
INTER="$WORK/node_modules/@fontsource/inter/files"
LUCIDE="$WORK/node_modules/lucide-static/font"

# Latin-1, a little punctuation, Latin Extended-A.
text_font() { # name, size, weight, more options
	"$WORK/node_modules/.bin/lv_font_conv" --bpp 4 --size "$2" --no-compress --format lvgl --lv-include lvgl.h --lv-font-name "$1" \
		--font "$INTER/inter-latin-$3-normal.woff" -r 0x20-0x7e,0xa0-0xff,0x2013,0x2014,0x2018,0x2019,0x201c-0x201e,0x2022,0x2026,0x20ac \
		--font "$INTER/inter-latin-ext-$3-normal.woff" -r 0x100-0x17f ${4:-} ${5:-} -o "ui/fonts/$1.c"
}
text_font font_xl 28 600
text_font font_lg 20 600 --lv-fallback font_icon
text_font font_md 16 500
text_font font_sm 14 500
"$WORK/node_modules/.bin/lv_font_conv" --bpp 4 --size 72 --no-compress --no-kerning --format lvgl --lv-include lvgl.h --lv-font-name font_num \
	--font "$INTER/inter-latin-700-normal.woff" --symbols '0123456789k+–' -o ui/fonts/font_num.c

SMALL="circle-x circle-check triangle-alert circle-alert circle-dashed clock flame megaphone check-check bell-ring wifi-off
cloud-off key-round eye eye-off volume-2 volume-x sun settings info server chevron-left chevron-right x
refresh-cw wifi wifi-high wifi-low wifi-zero lock arrow-big-up delete log-out languages check flask-conical"
LARGE="circle-check circle-dashed clock wifi-off cloud-off key-round circle-x log-out refresh-cw"
cat >"$WORK/icons.cjs" <<'JS'
const { writeFileSync } = require("node:fs");
const [, , codepoints, small, large, out] = process.argv;
const codes = require(codepoints);
const names = (list) => list.trim().split(/\s+/);
const define = (name) => {
  const bytes = [...Buffer.from(String.fromCodePoint(codes[name]))].map((b) => `\\x${b.toString(16)}`).join("");
  return `#define ICON_${name.toUpperCase().replaceAll("-", "_")} "${bytes}"`;
};
writeFileSync(out, `// Made by scripts/fonts.sh: characters of font_icon (20 px) and, for some, font_icon_big (64 px).\n#pragma once\n\n${names(small).map(define).join("\n")}\n`);
const ranges = (list) => names(list).map((n) => `0x${codes[n].toString(16)}`).join(",");
console.log(ranges(small), ranges(large));
JS
set -- $(node "$WORK/icons.cjs" "$LUCIDE/codepoints.json" "$SMALL" "$LARGE" ui/icons.h)
for font in "font_icon 20 $1" "font_icon_big 64 $2"; do
	set -- $font
	"$WORK/node_modules/.bin/lv_font_conv" --bpp 4 --size "$2" --no-compress --format lvgl --lv-include lvgl.h --lv-font-name "$1" \
		--font "$LUCIDE/lucide.ttf" -r "$3" -o "ui/fonts/$1.c"
done

# The logo, 96 px, as the C array that LVGL draws (RGB565, then the alpha channel).
node -e '
const { writeFileSync } = require("node:fs");
const sharp = require(process.argv[1]);
sharp("scripts/logo.svg", { density: 288 }).resize(96, 96).ensureAlpha().raw().toBuffer().then((px) => {
const n = px.length / 4;
const out = Buffer.alloc(n * 3);
for (let i = 0; i < n; i++) {
  const [r, g, b, a] = px.subarray(i * 4, i * 4 + 4);
  out.writeUInt16LE(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3), i * 2);
  out[n * 2 + i] = a;
}
const rows = [];
for (let i = 0; i < out.length; i += 24) rows.push("    " + [...out.subarray(i, i + 24)].join(", ") + ",");
writeFileSync("ui/fonts/logo.c", `// Made by scripts/fonts.sh.
#include "lvgl.h"

static const uint8_t pixels[] = {
${rows.join("\n")}
};

const lv_image_dsc_t logo = {
    .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565A8, .w = 96, .h = 96, .stride = 192},
    .data_size = sizeof(pixels),
    .data = pixels,
};
`);
});' "$WORK/node_modules/sharp"
