const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const { resolve_entry, find_toolchain } = require("../src/preview_paths");

// ====== load_preview ====== //
function load_preview() {
  const module = { exports: {} };
  const paths = { resolve_entry: async (api, resource) => resource, resolve_toolchain: async () => "C:/HPL Toolchain" };
  const sessions = { create_session: async options => ({ ...options, disposables: [], project: "C:/My App" }),
    rebuild_session: () => {}, schedule_rebuild: () => {}, stop_session: async session => { session.stopped = true; } };
  vm.runInNewContext(fs.readFileSync(path.join(__dirname, "../src/preview.js"), "utf8"), {
    module, require: name => name === "./preview_paths" ? paths : sessions
  });
  return module.exports;
}

// ====== create_session ====== //
function create_session() {
  const resource = { scheme: "file", fsPath: "C:/My App/main '$().hpl" };
  const watcher = { onDidChange() {}, onDidCreate() {}, onDidDelete() {} };
  const api = { workspace: { isTrusted: true, saveAll: async () => true,
    getWorkspaceFolder: () => undefined, createFileSystemWatcher: () => watcher },
    Uri: { file: fsPath => ({ fsPath }) }, RelativePattern: class RelativePattern {},
    commands: { executeCommand: async () => {} } };
  return { api, context: {}, sessions: new Map(), resource, output: { show() {} } };
}

// ====== test_preview_starts_native_session ====== //
test("test_preview_starts_native_session", async () => {
  const options = create_session();
  await load_preview().start_preview(options);
  assert.equal(options.sessions.get(options.resource.fsPath).entry, options.resource.fsPath);
});

// ====== test_preview_reuses_the_existing_session ====== //
test("test_preview_reuses_the_existing_session", async () => {
  const options = create_session();
  const preview = load_preview();
  await preview.start_preview(options);
  const first = options.sessions.get(options.resource.fsPath);
  await preview.start_preview(options);
  assert.equal(options.sessions.get(options.resource.fsPath), first);
});

// ====== test_preview_rejects_untrusted_execution ====== //
test("test_preview_rejects_untrusted_execution", async () => {
  const options = create_session();
  options.api.workspace.isTrusted = false;
  await assert.rejects(load_preview().start_preview(options), /workspace attendibile/);
  assert.equal(options.sessions.size, 0);
});

// ====== test_preview_rejects_virtual_documents ====== //
test("test_preview_rejects_virtual_documents", async () => {
  const options = create_session();
  options.resource.scheme = "untitled";
  await assert.rejects(load_preview().start_preview(options), /salvato sul disco/);
});

// ====== test_stop_preview_stops_native_session ====== //
test("test_stop_preview_stops_native_session", async () => {
  const options = create_session();
  const preview = load_preview();
  await preview.start_preview(options);
  const session = options.sessions.get(options.resource.fsPath);
  await preview.stop_previews(options.sessions);
  assert.equal(session.stopped, true);
  assert.equal(options.sessions.size, 0);
});

// ====== test_preview_resolves_configured_entry_relative_to_workspace ====== //
test("test_preview_resolves_configured_entry_relative_to_workspace", async () => {
  const folder = path.resolve(__dirname, "../..");
  const api = { workspace: {
    getConfiguration: () => ({ get: () => "examples/ui/composition/main.hpl" }),
    getWorkspaceFolder: () => ({ uri: { fsPath: folder } })
  }, Uri: { file: fsPath => ({ fsPath }) } };
  const entry = await resolve_entry(api, { fsPath: path.join(folder, "sidebar.hpl") });
  assert.equal(entry.fsPath, path.join(folder, "examples/ui/composition/main.hpl"));
});

// ====== test_preview_uses_the_current_window_document ====== //
test("test_preview_uses_the_current_window_document", async () => {
  const resource = { fsPath: path.resolve("main.hpl") };
  const api = { workspace: {
    getConfiguration: () => ({ get: () => "" }),
    openTextDocument: async () => ({ languageId: "hpl", getText: () => 'int main() { window("App", 800, 600) {} }' })
  } };
  assert.equal(await resolve_entry(api, resource), resource);
});

// ====== test_toolchain_search_accepts_empty_candidates ====== //
test("test_toolchain_search_accepts_empty_candidates", () => {
  assert.equal(find_toolchain([undefined, ""]), undefined);
});

// ====== test_preview_finds_main_in_files_with_other_names ====== //
test("test_preview_finds_main_in_files_with_other_names", async () => {
  const entry = { fsPath: path.resolve("app", "application.hpl") };
  const component = { fsPath: path.resolve("app", "sidebar.hpl") };
  const api = { workspace: {
    getConfiguration: () => ({ get: () => "" }), getWorkspaceFolder: () => undefined,
    openTextDocument: async uri => ({ languageId: "hpl", getText: () => uri === entry
      ? 'int main() { window("App", 800, 600) {} }' : "public component Sidebar {}" }),
    findFiles: async () => [component, entry]
  }, Uri: { file: fsPath => ({ fsPath }) } };
  assert.equal(await resolve_entry(api, component), entry);
});

