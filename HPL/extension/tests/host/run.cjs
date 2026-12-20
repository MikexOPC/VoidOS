const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vscode = require("vscode");

// ====== wait_until ====== //
async function wait_until(predicate) {
  const deadline = Date.now() + 30000;
  while (Date.now() < deadline) {
    if (predicate()) return;
    await new Promise(resolve => setTimeout(resolve, 200));
  }
  throw new Error("Timeout della verifica extension host");
}

// ====== run ====== //
async function run() {
  const root = path.resolve(__dirname, "../../..");
  const build = path.join(root, "..", "build");
  const previous = new Set(fs.readdirSync(build));
  const extension = vscode.extensions.getExtension("hpl-local.hpl-language");
  assert.ok(extension);
  await extension.activate();
  const document = await vscode.workspace.openTextDocument(path.join(root, "../examples/ui/composition/main.hpl"));
  await vscode.window.showTextDocument(document);
  const suggestions = await vscode.commands.executeCommand("vscode.executeCompletionItemProvider", document.uri, new vscode.Position(0, 0));
  for (const label of ["int", "public", "Container", "width", "Sidebar"]) {
    assert.ok(suggestions.items.some(item => item.label === label), label);
  }
  try { await verify_preview(document, build, previous); }
  finally { await vscode.commands.executeCommand("hpl.stopPreview"); }
  await wait_until(() => !fs.readdirSync(build).some(name => !previous.has(name) && name.startsWith("preview_")));
  fs.writeFileSync(path.join(build, "extension_host_results.json"), JSON.stringify({ version: extension.packageJSON.version, preview: "passed", gracefulStop: "passed" }, null, 2));
}

// ====== verify_preview ====== //
async function verify_preview(document, build, previous) {
  const commands = await vscode.commands.getCommands(true);
  assert.ok(commands.includes("hpl.preview"));
  assert.ok(commands.includes("hpl.stopPreview"));
  await vscode.commands.executeCommand("hpl.preview", document.uri);
  await wait_until(() => fs.readdirSync(build).some(name => !previous.has(name) && name.startsWith("preview_")
    && fs.readdirSync(path.join(build, name)).some(file => file.endsWith(".exe"))));
}

module.exports = { run };
