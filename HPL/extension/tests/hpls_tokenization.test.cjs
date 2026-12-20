const test = require("node:test");
const assert = require("node:assert/strict");
const path = require("node:path");
const { load_tokenizer } = require("../tools/load_tokenizer.cjs");
const has_engine = Boolean(process.env.HPL_VSCODE_ASAR);
let tokenizer;

test.before(async () => {
  if (has_engine) tokenizer = await load_tokenizer(path.join(__dirname, "../syntaxes/hpls_language.json"));
});
test.after(() => { if (tokenizer) tokenizer.registry.dispose(); });

// ====== read_scopes ====== //
function read_scopes(line, text) {
  const offset = line.indexOf(text);
  return tokenizer.grammar.tokenizeLine(line).tokens.find(token => token.startIndex <= offset && token.endIndex > offset).scopes;
}

// ====== test_hpls_colors_are_distinct_from_id_selectors ====== //
test("test_hpls_colors_are_distinct_from_id_selectors", { skip: !has_engine }, () => {
  const source = "#ABCDEF:hover { background: #112233; }";
  assert.ok(read_scopes(source, "#ABCDEF").includes("entity.other.attribute-name.id.hpls"));
  assert.ok(read_scopes(source, "#112233").includes("constant.other.color.rgb-value.hpls"));
  assert.ok(!read_scopes(source, "#112233").includes("entity.other.attribute-name.id.hpls"));
});

// ====== test_hpls_units_properties_and_values_are_distinct ====== //
test("test_hpls_units_properties_and_values_are_distinct", { skip: !has_engine }, () => {
  assert.ok(read_scopes("width: 240px;", "width").includes("support.type.property-name.hpls"));
  assert.ok(read_scopes("width: 240px;", "px").includes("keyword.other.unit.hpls"));
  assert.ok(read_scopes("direction: row;", "row").includes("support.constant.property-value.hpls"));
});
