const { check_buffers } = require("./runner");
const { read_local_issues, read_compiler_issues } = require("./parsing");
const DIAGNOSTIC_DELAY_MS = 150;

// ====== publish_local ====== //
function publish_local(document, collection, api) {
  const items = read_local_issues(document.getText()).map(issue => {
    const range = new api.Range(document.positionAt(issue.offset), document.positionAt(issue.offset + issue.length));
    const diagnostic = new api.Diagnostic(range, issue.message, api.DiagnosticSeverity.Error);
    diagnostic.code = issue.code; diagnostic.source = "HPL";
    return diagnostic;
  });
  collection.set(document.uri, items);
}

// ====== publish_compiler ====== //
function publish_compiler(state, output, error) {
  const { api, compilerErrors, entry } = state;
  const expanded = /#use\s+"[^"\r\n]+\.hpl"/.test(entry.getText());
  const items = read_compiler_issues(output).map(issue => {
    const line = expanded ? 0 : Math.min(issue.line, entry.lineCount - 1);
    const column = expanded ? 0 : Math.min(issue.column, entry.lineAt(line).text.length);
    const range = new api.Range(line, column, line, column + 1);
    const message = expanded ? `Sorgente espanso L${issue.line + 1}:${issue.column + 1}: ${issue.message}` : issue.message;
    const diagnostic = new api.Diagnostic(range, message, api.DiagnosticSeverity.Error);
    diagnostic.code = issue.code; diagnostic.source = "HPL check";
    return diagnostic;
  });
  if (error && !items.length) {
    items.push(new api.Diagnostic(new api.Range(0, 0, 0, 1), `Check HPL fallito: ${output.trim() || error.message}`, api.DiagnosticSeverity.Error));
  }
  compilerErrors.set(entry.uri, items);
}

// ====== invalidate_checks ====== //
function invalidate_checks(state) {
  state.revision++;
  for (const child of state.processes) child.kill();
  state.processes.clear();
}

// ====== register_diagnostics ====== //
function register_diagnostics(context, api) {
  const local = api.languages.createDiagnosticCollection("hpl-local");
  const compilerErrors = api.languages.createDiagnosticCollection("hpl-check");
  const state = { context, api, revision: 0, entries: new Map(), processes: new Set(), timers: new Map(), stopped: false };
  state.publish = (entry, output, error) => publish_compiler({ api, compilerErrors, entry }, output, error);
  const update = document => { if (["hpl", "hpls"].includes(document.languageId)) publish_local(document, local, api); };
  const check = document => schedule_check(state, document);
  context.subscriptions.push(local, compilerErrors, api.workspace.onDidOpenTextDocument(document => { update(document); check(document); }));
  context.subscriptions.push(api.workspace.onDidChangeTextDocument(event => {
    if (!["hpl", "hpls"].includes(event.document.languageId)) return;
    update(event.document); invalidate_checks(state); check(event.document);
  }));
  context.subscriptions.push(api.workspace.onDidSaveTextDocument(check));
  context.subscriptions.push(api.workspace.onDidCloseTextDocument(document => { local.delete(document.uri); compilerErrors.delete(document.uri); }));
  context.subscriptions.push({ dispose: () => {
    state.stopped = true;
    for (const timer of state.timers.values()) clearTimeout(timer);
    invalidate_checks(state);
  } });
  for (const document of api.workspace.textDocuments) { update(document); check(document); }
}

// ====== schedule_check ====== //
function schedule_check(state, document) {
  if (!["hpl", "hpls"].includes(document.languageId) || state.stopped) return;
  const key = state.api.workspace.getWorkspaceFolder(document.uri)?.uri.fsPath || document.uri.fsPath;
  clearTimeout(state.timers.get(key));
  state.timers.set(key, setTimeout(() => {
    state.timers.delete(key);
    check_buffers(state, document).catch(error => console.warn(`HPL check: ${error.message}`));
  }, DIAGNOSTIC_DELAY_MS));
}

module.exports = { register_diagnostics };