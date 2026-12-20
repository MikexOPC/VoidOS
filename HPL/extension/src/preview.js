const { resolve_toolchain, resolve_entry } = require("./preview_paths");
const { create_session, rebuild_session, schedule_rebuild, stop_session } = require("./preview/session");

// ====== update_status_bar ====== //
function update_status_bar(status_bar, state, count, detail) {
  if (!status_bar) return;
  if (count <= 0) { status_bar.hide(); return; }
  if (state === "building") {
    status_bar.text = `$(sync~spin) HPL Preview (${detail || "compilazione"})`;
    status_bar.tooltip = "Compilazione preview HPL in corso";
    status_bar.command = "hpl.stopPreview";
  } else if (state === "error") {
    status_bar.text = "$(error) HPL Preview: errore";
    status_bar.tooltip = detail || "Controlla il canale HPL Preview";
    status_bar.command = "hpl.stopPreview";
  } else {
    status_bar.text = `$(play) HPL Preview attiva${detail ? ` (${detail})` : ""}`;
    status_bar.tooltip = "Clicca per fermare la preview HPL";
    status_bar.command = "hpl.stopPreview";
  }
  status_bar.show();
}

// ====== register_preview ====== //
function register_preview(context, api) {
  const sessions = new Map();
  const output = api.window.createOutputChannel("HPL Preview");
  const status_bar = typeof api.window.createStatusBarItem === "function"
    ? api.window.createStatusBarItem(api.StatusBarAlignment?.Left ?? 1, 100) : undefined;
  let last_state = "running";
  let last_detail = "";
  const update = () => {
    update_status_bar(status_bar, last_state, sessions.size, last_detail);
    return api.commands.executeCommand("setContext", "hpl.previewActive", sessions.size > 0);
  };
  let operation = Promise.resolve();
  const enqueue = action => {
    operation = operation.then(action).catch(error => api.window.showErrorMessage(`HPL Preview — ${error.message}`));
    return operation;
  };
  const on_status = (state, detail) => {
    last_state = state;
    last_detail = detail || "";
    update_status_bar(status_bar, last_state, sessions.size, last_detail);
  };
  update();
  context.subscriptions.push(output);
  if (status_bar) context.subscriptions.push(status_bar);
  context.subscriptions.push(api.commands.registerCommand("hpl.preview", resource => enqueue(async () => {
    await start_preview({ context, api, sessions, resource, output, on_status, update }); await update();
  })));
  context.subscriptions.push(api.commands.registerCommand("hpl.stopPreview", () => enqueue(async () => {
    await stop_previews(sessions); await update();
  })));
  context.subscriptions.push({ dispose: () => { stop_previews(sessions); } });
}

// ====== start_preview ====== //
async function start_preview(options) {
  const { api, context, sessions, output, on_status, update } = options;
  if (!api.workspace.isTrusted) throw new Error("La preview richiede un workspace attendibile.");
  const resource = options.resource || api.window.activeTextEditor?.document.uri;
  if (!resource || resource.scheme !== "file") throw new Error("Apri un file HPL o HPLS salvato sul disco.");
  if (!await api.workspace.saveAll(false)) throw new Error("Salva i file del progetto prima della preview.");
  const entry = await resolve_entry(api, resource);
  if (!entry || entry.scheme !== "file") return;
  if (sessions.has(entry.fsPath)) { output.show(true); return; }
  const toolchain = await resolve_toolchain(context, api, entry);
  if (!toolchain) return;
  const onClosed = closed => {
    if (sessions.get(entry.fsPath) !== closed) return;
    sessions.delete(entry.fsPath);
    stop_session(closed).finally(() => { if (update) update(); });
  };
  const session = await create_session({ entry: entry.fsPath, toolchain, output, onStatus: on_status, onClosed });
  sessions.set(entry.fsPath, session);
  try { watch_session(session, api, entry); }
  catch (error) { sessions.delete(entry.fsPath); await stop_session(session); throw error; }
  output.show(true);
  await api.commands.executeCommand("setContext", "hpl.previewActive", true);
  rebuild_session(session);
}

// ====== watch_session ====== //
function watch_session(session, api, entry) {
  const folder = api.workspace.getWorkspaceFolder(entry)?.uri || api.Uri.file(session.project);
  const watcher = api.workspace.createFileSystemWatcher(new api.RelativePattern(folder, "**/*.{hpl,hpls}"));
  const changed = () => schedule_rebuild(session);
  session.disposables.push(watcher, watcher.onDidChange(changed), watcher.onDidCreate(changed), watcher.onDidDelete(changed));
}

// ====== stop_previews ====== //
async function stop_previews(sessions) {
  await Promise.all([...sessions.values()].map(stop_session));
  sessions.clear();
}

module.exports = { register_preview, start_preview, stop_previews };
