const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs/promises");
const path = require("node:path");
const { create_session, rebuild_session, stop_session } = require("../../src/preview/session");

// ====== test_native_preview_compiles_launches_recovers_and_cleans ====== //
test("test_native_preview_compiles_launches_recovers_and_cleans", async () => {
  const toolchain = path.resolve(__dirname, "../../..");
  const project = await fs.mkdtemp(path.join(toolchain, "build", "native_project_"));
  const entry = path.join(project, "main '$().hpl");
  const output = { append() {}, appendLine() {} };
  await fs.writeFile(entry, 'int main() { window("Preview Test", 320, 240) {} return 0; }');
  const session = await create_session({ entry, toolchain, output });
  try {
    await rebuild_session(session);
    assert.ok(session.application?.pid);
    const previous = session.executable;
    await fs.writeFile(entry, "int main() { invalid syntax }");
    await rebuild_session(session);
    assert.equal(session.executable, previous);
    await fs.writeFile(entry, 'int main() { window("Updated", 400, 300) {} return 0; }');
    await rebuild_session(session);
    assert.notEqual(session.executable, previous);
  } finally {
    await stop_session(session);
    await fs.rm(project, { recursive: true, force: true });
  }
  await assert.rejects(fs.stat(session.directory), { code: "ENOENT" });
});
