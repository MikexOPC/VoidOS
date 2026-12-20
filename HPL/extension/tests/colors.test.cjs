const test = require("node:test");
const assert = require("node:assert/strict");
const { create_color_provider } = require("../src/colors");
const api = {
  Range: class Range { constructor(start, end) { this.start = start; this.end = end; } },
  Color: class Color { constructor(red, green, blue, alpha) { Object.assign(this, { red, green, blue, alpha }); } },
  ColorInformation: class ColorInformation { constructor(range, color) { Object.assign(this, { range, color }); } },
  ColorPresentation: class ColorPresentation { constructor(label) { this.label = label; } }
};

// ====== test_color_picker_distinguishes_selectors_comments_and_strings ====== //
test("test_color_picker_distinguishes_selectors_comments_and_strings", () => {
  const source = '#ABCDEF { background: #112233; } // color: #FFFFFF\ntext: "background: #FFFFFF"; /* color: #FFFFFF */';
  const document = { getText: () => source, positionAt: offset => offset };
  const colors = create_color_provider(api).provideDocumentColors(document);
  assert.equal(colors.length, 1);
  assert.equal(source.slice(colors[0].range.start, colors[0].range.end), "#112233");
});

// ====== test_color_presentations_use_uppercase_hex ====== //
test("test_color_presentations_use_uppercase_hex", () => {
  const presentation = create_color_provider(api).provideColorPresentations({ red: 1, green: 0.5, blue: 0 });
  assert.equal(presentation[0].label, "#FF8000");
});
