const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs/promises");
const path = require("node:path");
const { is_inside_directory, resolve_contained_path, has_main_function } = require("../src/path_safety");
const { collect_sources } = require("../src/diagnostics/snapshot");
const { resolve_entry } = require("../src/preview_paths");

// ====== test_is_inside_directory_blocks_traversal_and_prefix_tricks ====== //
test("test_is_inside_directory_blocks_traversal_and_prefix_tricks", () => {
  const root = path.resolve("workspace", "proj");
  assert.equal(is_inside_directory(path.join(root, "sub", "a.hpl"), root), true);
  assert.equal(is_inside_directory(root, root), true);
  assert.equal(is_inside_directory(path.resolve("workspace", "proj_evil", "a.hpl"), root), false);
  assert.equal(is_inside_directory(path.resolve("workspace", "secret.txt"), root), false);
  assert.equal(is_inside_directory(`${root}\0.txt`, root), false);
});

// ====== test_resolve_contained_path_rejects_escape ====== //
test("test_resolve_contained_path_rejects_escape", () => {
  const root = path.resolve("workspace", "proj");
  const sub = path.join(root, "ui");
  assert.equal(resolve_contained_path(sub, "style.hpls", root), path.join(sub, "style.hpls"));
  assert.equal(resolve_contained_path(sub, "../../secret.txt", root), undefined);
  assert.equal(resolve_contained_path(sub, "a\0b.hpl", root), undefined);
});

// ====== test_has_main_function_ignores_comments_and_strings ====== //
test("test_has_main_function_ignores_comments_and_strings", () => {
  assert.equal(has_main_function("// int main() { return 0; }"), false);
  assert.equal(has_main_function("/* int main() { return 0; } */"), false);
  assert.equal(has_main_function('string s = "int main() { }";'), false);
  assert.equal(has_main_function("int main() { return 0; }"), true);
});

// ====== test_collect_sources_blocks_parent_traversal_import ====== //
test("test_collect_sources_blocks_parent_traversal_import", async () => {
  const root = path.resolve(__dirname, "../..");
  const outer = await fs.mkdtemp(path.join(root, "build", "sec_outer_"));
  const project = path.join(outer, "proj");
  await fs.mkdir(project, { recursive: true });
  const secret = path.join(outer, "secret.hpl");
  const entry = path.join(project, "main.hpl");
  await fs.writeFile(secret, "int segreto = 42;");
  await fs.writeFile(entry, '#use "../secret.hpl";\nint main() { return 0; }');
  try {
    const sources = await collect_sources(entry, [], project);
    assert.equal(sources.size, 1);
    assert.equal(sources.has(path.resolve(entry)), true);
    assert.equal(sources.has(path.resolve(secret)), false);
  } finally {
    await fs.rm(outer, { recursive: true, force: true });
  }
});

// ====== test_resolve_entry_rejects_relative_escape ====== //
test("test_resolve_entry_rejects_relative_escape", async () => {
  const folder = path.resolve("workspace", "proj");
  const api = { workspace: {
    getConfiguration: () => ({ get: () => "../outside.hpl" }),
    getWorkspaceFolder: () => ({ uri: { fsPath: folder } })
  }, Uri: { file: fsPath => ({ fsPath }) } };
  await assert.rejects(resolve_entry(api, { fsPath: path.join(folder, "main.hpl") }), /dentro il workspace/);
});
