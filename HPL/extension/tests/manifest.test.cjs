const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const root = path.resolve(__dirname, "..");
const manifest = require("../package.json");
const configuration = require("../language_configuration.json");
const hplsConfiguration = require("../hpls_configuration.json");
const grammar = require("../syntaxes/hpl_language.json");
const hplsGrammar = require("../syntaxes/hpls_language.json");
const hplSnippets = require("../snippets/hpl.json");
const hplsSnippets = require("../snippets/hpls.json");

test("test_manifest_registers_hpl_hpls_and_existing_assets", () => {
  const hpl = manifest.contributes.languages.find((l) => l.id === "hpl");
  const hpls = manifest.contributes.languages.find((l) => l.id === "hpls");
  assert.ok(hpl, "linguaggio hpl presente");
  assert.ok(hpls, "linguaggio hpls presente");
  assert.deepEqual(hpl.extensions, [".hpl"]);
  assert.deepEqual(hpls.extensions, [".hpls"]);
  const assets = [
    manifest.icon,
    manifest.main,
    hpl.configuration,
    hpl.icon.light,
    hpl.icon.dark,
    hpls.configuration,
    hpls.icon.light,
    hpls.icon.dark,
    ...manifest.contributes.grammars.map((g) => g.path),
    ...manifest.contributes.snippets.map((s) => s.path),
    ...manifest.contributes.themes.map((theme) => theme.path)
  ];
  for (const asset of assets) {
    assert.ok(fs.statSync(path.join(root, asset)).isFile(), `asset mancante: ${asset}`);
  }
});

test("test_extension_has_zero_npm_dependencies", () => {
  assert.equal(manifest.private, true);
  assert.equal(manifest.dependencies, undefined);
  assert.ok(Object.keys(hplSnippets).length >= 10);
  assert.ok(Object.keys(hplsSnippets).length >= 4);
});

test("test_language_configuration_matches_current_hpl_and_hpls_delimiters", () => {
  assert.deepEqual(configuration.comments, { lineComment: "//", blockComment: ["/*", "*/"] });
  assert.deepEqual(configuration.brackets, [["{", "}"], ["(", ")"], ["[", "]"]]);
  assert.deepEqual(hplsConfiguration.comments, { lineComment: "//", blockComment: ["/*", "*/"] });
  const increase = new RegExp(configuration.indentationRules.increaseIndentPattern);
  assert.ok(increase.test("int main() {"));
  assert.ok(increase.test("    Button option1 {"));
  assert.ok(!increase.test('print("{");'));
});

test("test_icons_are_valid_png_files", () => {
  for (const iconPath of ["icons/hpl.png", "icons/hpls.png"]) {
    const bytes = fs.readFileSync(path.join(root, iconPath));
    assert.deepEqual([...bytes.subarray(0, 8)], [137, 80, 78, 71, 13, 10, 26, 10]);
  }
});

test("test_grammars_reference_existing_rules_and_match_scopes", () => {
  assert.equal(grammar.scopeName, "source.hpl");
  assert.equal(hplsGrammar.scopeName, "source.hpls");
  for (const rule of grammar.patterns) assert.ok(grammar.repository[rule.include.slice(1)]);
  for (const rule of hplsGrammar.patterns) assert.ok(hplsGrammar.repository[rule.include.slice(1)]);
});
