const test = require("node:test");
const assert = require("node:assert/strict");
const { read_local_issues, read_compiler_issues } = require("../../src/diagnostics/parsing");

// ====== test_local_ui_errors_are_detected_before_save ====== //
test("test_local_ui_errors_are_detected_before_save", () => {
  const issues = read_local_issues("public Container Chat { width: 100%; }");
  assert.deepEqual(issues.map(issue => issue.code), ["HPL-UI-COMPONENT", "HPL-UI-UNIT"]);
  assert.equal(issues[0].offset, 0);
});

// ====== test_local_ui_diagnostics_ignore_strings_and_comments ====== //
test("test_local_ui_diagnostics_ignore_strings_and_comments", () => {
  assert.deepEqual(read_local_issues('// public Container Fake {}\nprint("width: 100%");'), []);
});

// ====== test_compiler_diagnostic_position_and_code_are_parsed ====== //
test("test_compiler_diagnostic_position_and_code_are_parsed", () => {
  const issues = read_compiler_issues("HPLC_ERR L12:18 E1402 elemento o componente UI non definito (trovato 'ChatContainer')");
  assert.equal(issues[0].line, 11);
  assert.equal(issues[0].column, 17);
  assert.equal(issues[0].code, "E1402");
});

// ====== test_compiler_diagnostic_without_location_is_preserved ====== //
test("test_compiler_diagnostic_without_location_is_preserved", () => {
  const issues = read_compiler_issues("HPLC_ERR E1402 espansione UI ricorsiva o limite superato");
  assert.equal(issues.length, 1);
  assert.equal(issues[0].code, "E1402");
});
