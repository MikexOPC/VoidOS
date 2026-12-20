const test = require("node:test");
const assert = require("node:assert/strict");
const path = require("node:path");
const fs = require("node:fs");
const { load_tokenizer } = require("../tools/load_tokenizer.cjs");
const has_engine = Boolean(process.env.HPL_VSCODE_ASAR);
let tokenizer;

test.before(async () => {
  if (has_engine) tokenizer = await load_tokenizer(path.join(__dirname, "../syntaxes/hpl_language.json"));
});
test.after(() => { if (tokenizer) tokenizer.registry.dispose(); });

// ====== read_scopes ====== //
function read_scopes(line, text, state) {
  const report = tokenizer.grammar.tokenizeLine(line, state);
  const offset = line.indexOf(text);
  const token = report.tokens.find((token) => token.startIndex <= offset && token.endIndex > offset);
  assert.ok(token, `${text}: ${line}`);
  return token.scopes;
}

test("test_keywords_types_and_functions_are_scoped", { skip: !has_engine }, () => {
  assert.ok(read_scopes("int main() {", "int").includes("storage.type.hpl"));
  assert.ok(read_scopes("int main() {", "main").includes("entity.name.function.hpl"));
  assert.ok(read_scopes("if (true) {", "if").includes("keyword.control.hpl"));
  assert.ok(read_scopes("if (true) {", "true").includes("constant.language.boolean.hpl"));
});

test("test_function_declaration_captures_void_and_function_name", { skip: !has_engine }, () => {
  const line = "function void saluta() {";
  assert.ok(read_scopes(line, "function").includes("storage.type.function.hpl"));
  assert.ok(read_scopes(line, "void").includes("storage.type.hpl"));
  assert.ok(read_scopes(line, "saluta").includes("entity.name.function.hpl"));
});

test("test_strings_mask_keywords_and_support_format_slots", { skip: !has_engine }, () => {
  const line = 'print("if %d\\n", 42);';
  assert.ok(read_scopes(line, "if").includes("string.quoted.double.hpl"));
  assert.ok(!read_scopes(line, "if").includes("keyword.control.hpl"));
  assert.ok(read_scopes(line, "%d").includes("constant.other.placeholder.hpl"));
  assert.ok(read_scopes(line, "\\n").includes("constant.character.escape.hpl"));
});

test("test_invalid_escape_is_distinct_from_valid_escape", { skip: !has_engine }, () => {
  assert.ok(read_scopes('print("\\q");', "\\q").includes("invalid.illegal.escape.hpl"));
});

test("test_comments_mask_keywords_and_block_comments_cross_lines", { skip: !has_engine }, () => {
  assert.ok(read_scopes("// if true", "if").includes("comment.line.double-slash.hpl"));
  const first = tokenizer.grammar.tokenizeLine("/* inizio");
  assert.ok(read_scopes("if true */", "if", first.ruleStack).includes("comment.block.hpl"));
});

test("test_unterminated_strings_do_not_color_the_next_line", { skip: !has_engine }, () => {
  const first = tokenizer.grammar.tokenizeLine('print("aperta');
  assert.ok(read_scopes("if (true) {", "if", first.ruleStack).includes("keyword.control.hpl"));
});

test("test_builtins_operators_numbers_and_bindings_are_scoped", { skip: !has_engine }, () => {
  assert.ok(read_scopes("parse_int(getline())", "parse_int").includes("support.function.hpl"));
  assert.ok(read_scopes("let numero = 42;", "let").includes("storage.modifier.hpl"));
  assert.ok(read_scopes("let numero = 42;", "42").includes("constant.numeric.integer.hpl"));
  assert.ok(read_scopes("numero >= 42", ">=").includes("keyword.operator.hpl"));
});

test("test_versioned_example_tokenizes_without_invalid_scopes", { skip: !has_engine }, () => {
  const source = fs.readFileSync(path.join(__dirname, "../examples/editor_preview.hpl"), "utf8");
  let state;
  for (const line of source.split(/\r?\n/)) {
    const report = tokenizer.grammar.tokenizeLine(line, state);
    assert.ok(!report.tokens.some((token) => token.scopes.some((scope) => scope.startsWith("invalid."))));
    state = report.ruleStack;
  }
});

// ====== test_component_declarations_and_instances_have_distinct_scopes ====== //
test("test_component_declarations_and_instances_have_distinct_scopes", { skip: !has_engine }, () => {
  assert.ok(read_scopes("public component Sidebar {", "Sidebar").includes("entity.name.type.component.hpl"));
  assert.ok(read_scopes("Sidebar sidebar {", "sidebar").includes("entity.other.attribute-name.id.hpl"));
  assert.ok(read_scopes("width: 240px;", "px").includes("keyword.other.unit.hpl"));
});
