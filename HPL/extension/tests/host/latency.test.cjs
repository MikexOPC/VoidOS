const test = require("node:test");
const assert = require("node:assert/strict");
const { register_component_completions } = require("../../src/components");

// ====== test_component_completion_returns_synchronously_without_import_io ====== //
test("test_component_completion_returns_synchronously_without_import_io", () => {
  let provider;
  let opened = 0;
  const disposable = { dispose() {} };
  const api = {
    workspace: { textDocuments: [], onDidOpenTextDocument: () => disposable,
      onDidChangeTextDocument: () => disposable, openTextDocument: () => { opened++; } },
    languages: { registerCompletionItemProvider: (selector, candidate) => { provider = candidate; return disposable; } },
    CompletionItem: class CompletionItem { constructor(label) { this.label = label; } },
    CompletionItemKind: { Class: 1 }, SnippetString: class SnippetString {}
  };
  register_component_completions({ subscriptions: [] }, api);
  const document = { uri: { fsPath: "main.hpl" }, getText: () => 'public component Chat {}\n#use "chat.hpl";' };
  const started = performance.now();
  for (let iteration = 0; iteration < 1000; iteration++) {
    const result = provider.provideCompletionItems(document);
    assert.ok(Array.isArray(result));
    assert.equal(result[0].label, "Chat");
  }
  console.log(`1000 completamenti locali: ${(performance.now() - started).toFixed(2)} ms`);
  assert.equal(opened, 0);
});
