const fs = require("node:fs");
const path = require("node:path");
const { execFile } = require("node:child_process");
const { find_toolchain } = require("../preview_paths");
const { find_entry } = require("./entry");
const { create_snapshot, remove_snapshot } = require("./snapshot");

// ====== check_buffers ====== //
async function check_buffers(state, document) {
  const { api, context } = state;
  if (!api.workspace.isTrusted || document.uri.scheme !== "file" || state.stopped) return;
  const revision = state.revision;
  const config = api.workspace.getConfiguration("hpl", document.uri);
  const roots = (api.workspace.workspaceFolders || []).map(folder => folder.uri.fsPath);
  const toolchain = find_toolchain([config.get("toolchainPath"), process.env.HPL_HOME, context.extensionPath, ...roots]);
  if (!toolchain) return;
  const owner = api.workspace.getWorkspaceFolder(document.uri)?.uri.fsPath || path.dirname(document.uri.fsPath);
  const entry = await find_entry(api, document, config, state.entries.get(owner));
  if (!entry || state.revision !== revision || state.stopped) return;
  state.entries.set(owner, entry.uri.fsPath);
  const snapshot = await create_snapshot({ entry: entry.uri.fsPath, documents: api.workspace.textDocuments, toolchain, root: owner });
  try {
    if (state.revision !== revision || state.stopped) return;
    const result = await run_check(state, snapshot, toolchain);
    if (state.revision === revision && !state.stopped) state.publish(entry, result.output, result.error);
  } finally { await remove_snapshot(snapshot); }
}

// ====== run_check ====== //
function run_check(state, snapshot, toolchain) {
  const compiler = path.join(toolchain, "build", "hplc_self.exe");
  if (!fs.existsSync(compiler)) {
    return Promise.resolve({ output: "Compilatore build/hplc_self.exe non trovato.", error: new Error("missing compiler") });
  }
  return new Promise(resolve => {
    const child = execFile(compiler, ["check", snapshot.entry],
      { cwd: toolchain, windowsHide: true, timeout: 15000, maxBuffer: 1024 * 1024 }, (error, stdout, stderr) => {
        state.processes.delete(child);
        resolve({ output: stdout + stderr, error });
      });
    state.processes.add(child);
  });
}

module.exports = { check_buffers };
