const test = require("node:test");
const assert = require("node:assert/strict");
const theme = require("../../themes/hpl_midnight.json");
const manifest = require("../../package.json");

// ====== luminance ====== //
function luminance(hex) {
  const channels = [1, 3, 5].map(offset => parseInt(hex.slice(offset, offset + 2), 16) / 255)
    .map(value => value <= 0.04045 ? value / 12.92 : ((value + 0.055) / 1.055) ** 2.4);
  return channels[0] * 0.2126 + channels[1] * 0.7152 + channels[2] * 0.0722;
}

// ====== test_theme_text_pairs_have_readable_contrast ====== //
test("test_theme_text_pairs_have_readable_contrast", () => {
  for (const prefix of ["editor", "editorSuggestWidget", "sideBar", "statusBar", "input", "button"]) {
    const first = luminance(theme.colors[`${prefix}.foreground`]);
    const second = luminance(theme.colors[`${prefix}.background`]);
    assert.ok((Math.max(first, second) + 0.05) / (Math.min(first, second) + 0.05) >= 4.5, prefix);
  }
});

// ====== test_completion_delay_defaults_to_zero ====== //
test("test_completion_delay_defaults_to_zero", () => {
  for (const language of ["hpl", "hpls"]) {
    assert.equal(manifest.contributes.configurationDefaults[`[${language}]`]["editor.quickSuggestionsDelay"], 0);
  }
});
