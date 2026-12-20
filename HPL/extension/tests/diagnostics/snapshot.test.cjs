const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs/promises");
const path = require("node:path");
const { execFileSync } = require("node:child_process");
const { create_snapshot, remove_snapshot } = require("../../src/diagnostics/snapshot");
const { read_compiler_issues } = require("../../src/diagnostics/parsing");
const root = path.resolve(__dirname, "../../..");

// ====== test_snapshot_checks_unsaved_imports_and_preserves_user_files ====== //
test("test_snapshot_checks_unsaved_imports_and_preserves_user_files", async () => {
  const project = await fs.mkdtemp(path.join(root, "build", "buffer_test_"));
  const entry = path.join(project, "main.hpl");
  const imported = path.join(project, "sidebar.hpl");
  const main = '#use "sidebar.hpl";\nint main() { window("Test", 800, 600) { Sidebar sidebar {} } return 0; }';
  const original = 'public component Sidebar { Text { text: "Menu"; } }';
  await fs.writeFile(entry, main);
  await fs.writeFile(imported, original);
  const documents = [{ uri: { scheme: "file", fsPath: imported }, getText: () => 'public Container Sidebar {}' }];
  const snapshot = await create_snapshot({ entry, documents, toolchain: root });
  try {
    let output = "";
    try { execFileSync(path.join(root, "build/hplc_self.exe"), ["check", snapshot.entry], { cwd: root, encoding: "utf8" }); }
    catch (error) { output = error.stdout; }
    assert.ok(read_compiler_issues(output).length > 0);
    assert.equal(await fs.readFile(imported, "utf8"), original);
  } finally { await remove_snapshot(snapshot); await fs.rm(project, { recursive: true, force: true }); }
  await assert.rejects(fs.stat(snapshot.directory), { code: "ENOENT" });
});

// ====== test_snapshot_uses_unsaved_main_instead_of_disk ====== //
test("test_snapshot_uses_unsaved_main_instead_of_disk", async () => {
  const project = await fs.mkdtemp(path.join(root, "build", "buffer_test_"));
  const entry = path.join(project, "main.hpl");
  const original = "int main() { return 0; }";
  await fs.writeFile(entry, original);
  const documents = [{ uri: { scheme: "file", fsPath: entry }, getText: () => 'int main() { int count = "wrong"; return 0; }' }];
  const snapshot = await create_snapshot({ entry, documents, toolchain: root });
  try {
    let output = "";
    try { execFileSync(path.join(root, "build/hplc_self.exe"), ["check", snapshot.entry], { cwd: root, encoding: "utf8" }); }
    catch (error) { output = error.stdout; }
    assert.ok(read_compiler_issues(output).some(issue => issue.code === "E0215"));
    assert.equal(await fs.readFile(entry, "utf8"), original);
  } finally { await remove_snapshot(snapshot); await fs.rm(project, { recursive: true, force: true }); }
});

// ====== test_snapshot_accepts_imports_without_semicolons ====== //
test("test_snapshot_accepts_imports_without_semicolons", async () => {
  const project = await fs.mkdtemp(path.join(root, "build", "chat_import_"));
  const entry = path.join(project, "main.hpl");
  const imported = path.join(project, "chat.hpl");
  await fs.writeFile(entry, '#use "chat.hpl"\nint main() {\n window("Test", 800, 600) {\n Container layout {\n Chat ChatBox {};\n }\n }\n return 0;\n}');
  await fs.writeFile(imported, '#use "style.hpls"\n\npublic component Chat {\n Container ChatBox {\n width: 200px;\n height: 60px;\n Rectangle ChatUi {\n width: 200px;\n height: 60px;\n }\n }\n}');
  await fs.writeFile(path.join(project, "style.hpls"), "window { background: #FFFFFF; }");
  const snapshot = await create_snapshot({ entry, documents: [], toolchain: root });
  try {
    assert.equal((await fs.readdir(snapshot.directory)).length, 3);
    const output = execFileSync(path.join(root, "build/hplc_self.exe"), ["check", snapshot.entry], { cwd: root, encoding: "utf8" });
    assert.match(output, /CHECK OK/);
  } finally { await remove_snapshot(snapshot); await fs.rm(project, { recursive: true, force: true }); }
});
