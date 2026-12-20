const test = require("node:test");
const assert = require("node:assert/strict");
const { create_general_items, create_inline_property_items } = require("../../src/completions/general");
const manifest = require("../../package.json");
const api = { CompletionItem: class CompletionItem { constructor(label) { this.label = label; } },
  CompletionItemKind: { Keyword: 1, TypeParameter: 2, Snippet: 3, Property: 4 },
  SnippetString: class SnippetString { constructor(value) { this.value = value; } } };

// ====== test_general_completions_include_types_keywords_and_structures ====== //
test("test_general_completions_include_types_keywords_and_structures", () => {
  const items = create_general_items(api);
  for (const label of ["public", "component", "let", "int", "string", "main"]) {
    assert.ok(items.some(item => item.label === label), label);
  }
  assert.ok(items.some(item => item.insertText?.value.includes("public component")));
});

// ====== test_inline_ui_completions_include_geometry_and_text ====== //
test("test_inline_ui_completions_include_geometry_and_text", () => {
  const items = create_inline_property_items(api);
  for (const label of ["width", "height", "background", "text", "text_color"]) {
    assert.ok(items.some(item => item.label === label), label);
  }
});

// ====== test_suggestions_default_to_automatic_for_both_languages ====== //
test("test_suggestions_default_to_automatic_for_both_languages", () => {
  for (const language of ["hpl", "hpls"]) {
    assert.equal(manifest.contributes.configurationDefaults[`[${language}]`]["editor.quickSuggestions"].other, "on");
  }
});
