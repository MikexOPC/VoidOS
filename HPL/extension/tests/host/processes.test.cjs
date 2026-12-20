const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const { EventEmitter } = require("node:events");

// ====== test_compiler_runs_without_shell_and_preserves_arguments ====== //
test("test_compiler_runs_without_shell_and_preserves_arguments", async () => {
  const calls = [];
  const child = new EventEmitter();
  child.stdout = new EventEmitter();
  child.stderr = new EventEmitter();
  const module = { exports: {} };
  const spawn = (...arguments) => { calls.push(arguments); return child; };
  vm.runInNewContext(fs.readFileSync(path.join(__dirname, "../../src/preview/processes.js"), "utf8"), {
    module, require: name => name === "node:child_process" ? { spawn } : require(name),
    setTimeout, clearTimeout, process
  });
  const session = { compiler: "C:/HPL Toolchain/hplc_self.exe", toolchain: "C:/HPL Toolchain",
    entry: "C:/App/main '$().hpl", output: { append() {}, appendLine() {} } };
  const completed = module.exports.compile_application(session, "C:/App/output.exe");
  assert.equal(calls[0][0], session.compiler);
  assert.deepEqual(Array.from(calls[0][1]), ["build", session.entry, "C:/App/output.exe"]);
  assert.equal(calls[0][2].shell, false);
  child.emit("close", 0);
  assert.equal(await completed, true);
});
