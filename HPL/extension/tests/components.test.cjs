const test = require("node:test");
const assert = require("node:assert/strict");
const path = require("node:path");
const { read_component_names, create_component_items } = require("../src/components");

// ====== test_component_completion_reads_exported_declarations ====== //
test("test_component_completion_reads_exported_declarations", () => {
  assert.deepEqual(read_component_names('public component Sidebar {\n}\npublic component Chat {}'), ["Sidebar", "Chat"]);
});

// ====== test_component_completion_ignores_component_words_in_strings ====== //
test("test_component_completion_ignores_component_words_in_strings", () => {
  assert.deepEqual(read_component_names('print("public component Fake {}");'), []);
});

// ====== test_component_completion_reads_parent_directory_imports ====== //
test("test_component_completion_reads_parent_directory_imports", async () => {
  let provider;
  const directory = path.resolve("project", "ui");
  const api = {
    languages: { registerCompletionItemProvider: (selector, registered) => { assert.equal(selector, "hpl"); provider = registered; } },
    Uri: { file: fsPath => ({ fsPath }) },
    workspace: { openTextDocument: async resource => {
      assert.equal(resource.fsPath, path.resolve(directory, "../sidebar.hpl"));
      return { getText: () => "public component Sidebar {}" };
    } },
    CompletionItem: class CompletionItem { constructor(label) { this.label = label; } },
    CompletionItemKind: { Class: 1 }, SnippetString: class SnippetString {}
  };

  const items = await create_component_items({ uri: { fsPath: path.join(directory, "main.hpl") },
    getText: () => '#use "../sidebar.hpl";' }, api);
  assert.deepEqual(items.map(item => item.label), ["Sidebar"]);
});
