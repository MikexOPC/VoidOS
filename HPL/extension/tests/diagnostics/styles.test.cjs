const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs/promises");
const path = require("node:path");
const { create_snapshot, remove_snapshot } = require("../../src/diagnostics/snapshot");
const root = path.resolve(__dirname, "../../..");

// ====== test_dirty_hpls_and_import_cycle_are_snapshotted_once ====== //
test("test_dirty_hpls_and_import_cycle_are_snapshotted_once", async () => {
  const project = await fs.mkdtemp(path.join(root, "build", "style_buffer_"));
  const entry = path.join(project, "main.hpl");
  const style = path.join(project, "layout.hpls");
  await fs.writeFile(entry, '#use "layout.hpls";\n#use "main.hpl";\nint main() { return 0; }');
  await fs.writeFile(style, "window { background: #000000; }");
  const documents = [{ uri: { scheme: "file", fsPath: style }, getText: () => "window { background: #112233; }" }];
  const snapshot = await create_snapshot({ entry, documents, toolchain: root });
  try {
    const files = await fs.readdir(snapshot.directory);
    assert.equal(files.length, 2);
    const captured = files.find(filename => filename.endsWith("layout.hpls"));
    assert.match(await fs.readFile(path.join(snapshot.directory, captured), "utf8"), /#112233/);
    assert.match(await fs.readFile(style, "utf8"), /#000000/);
  } finally { await remove_snapshot(snapshot); await fs.rm(project, { recursive: true, force: true }); }
});
