const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs/promises");
const path = require("node:path");
const { register_diagnostics } = require("../../src/diagnostics/controller");
const root = path.resolve(__dirname, "../../..");

// ====== wait_for ====== //
async function wait_for(predicate) {
  const deadline = Date.now() + 10000;
  while (Date.now() < deadline) {
    if (predicate()) return;
    await new Promise(resolve => setTimeout(resolve, 20));
  }
  throw new Error("Timeout diagnostica live");
}

// ====== create_api ====== //
function create_api(document) {
  const collections = new Map();
  const events = {};
  const disposable = { dispose() {} };
  const workspace = { isTrusted: true, textDocuments: [document], workspaceFolders: [],
    getConfiguration: () => ({ get: name => name === "toolchainPath" ? root : "" }),
    getWorkspaceFolder: () => undefined, openTextDocument: async () => document };
  for (const name of ["Open", "Save", "Close", "Change"]) {
    workspace[`onDid${name}TextDocument`] = callback => { events[name] = callback; return disposable; };
  }
  const api = { workspace, Uri: { file: fsPath => ({ fsPath, scheme: "file" }) }, DiagnosticSeverity: { Error: 0 },
    languages: { createDiagnosticCollection: name => {
      const collection = { items: [], set: (uri, items) => { collection.items = items; }, delete() {}, dispose() {} };
      collections.set(name, collection); return collection;
    } },
    Range: class Range {}, Diagnostic: class Diagnostic { constructor(range, message) { this.message = message; } } };
  return { api, events, collections };
}

// ====== test_editor_change_publishes_full_check_without_saving ====== //
test("test_editor_change_publishes_full_check_without_saving", async () => {
  const project = await fs.mkdtemp(path.join(root, "build", "live_check_"));
  const entry = path.join(project, "main.hpl");
  const original = "int main() { return 0; }";
  await fs.writeFile(entry, original);
  let source = original;
  const document = { uri: { scheme: "file", fsPath: entry }, languageId: "hpl", isDirty: true,
    getText: () => source, positionAt: offset => ({ line: 0, character: offset }),
    lineCount: 1, lineAt: () => ({ text: source }) };
  const { api, events, collections } = create_api(document);
  const context = { extensionPath: path.join(root, "extension"), subscriptions: [] };
  register_diagnostics(context, api);
  try {
    source = 'int main() { int count = "wrong"; return 0; }';
    events.Change({ document });
    await wait_for(() => collections.get("hpl-check").items.some(item => item.code === "E0215"));
    source = original;
    events.Change({ document });
    await wait_for(() => collections.get("hpl-check").items.length === 0);
    assert.equal(await fs.readFile(entry, "utf8"), original);
  } finally {
    for (const subscription of context.subscriptions) subscription.dispose();
    await fs.rm(project, { recursive: true, force: true });
  }
});
