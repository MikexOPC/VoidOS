const path = require("node:path");

// ====== register_source_index ====== //
function register_source_index(context, api) {
  const index = new Map();
  const refresh = async document => {
    if (!["hpl", "hpls"].includes(document.languageId)) return;
    index.set(document.uri.fsPath, document.getText());
    const directory = path.dirname(document.uri.fsPath);
    const imports = [...document.getText().matchAll(/#use\s+"([^"\r\n]+)"[ \t]*;?/g)].slice(0, 64);
    for (const match of imports) {
      const filename = path.resolve(directory, match[1]);
      if (index.has(filename)) continue;
      try { await api.workspace.openTextDocument(api.Uri.file(filename)); }
      catch (error) { console.warn(`HPL indice: ${error.message}`); }
    }
  };
  context.subscriptions.push(api.workspace.onDidOpenTextDocument(refresh));
  context.subscriptions.push(api.workspace.onDidChangeTextDocument(event => refresh(event.document)));
  context.subscriptions.push(api.workspace.onDidCloseTextDocument(document => index.delete(document.uri.fsPath)));
  for (const document of api.workspace.textDocuments) refresh(document);
  return index;
}

module.exports = { register_source_index };
