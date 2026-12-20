const path = require("node:path");
const { is_inside_directory, has_main_function } = require("../path_safety");

// ====== find_entry ====== //
async function find_entry(api, document, config, previous) {
  const configured = config.get("preview.entry");
  const folder = api.workspace.getWorkspaceFolder(document.uri);
  if (configured) {
    const directory = folder?.uri.fsPath || path.dirname(document.uri.fsPath);
    const target = path.resolve(directory, configured);
    if (!path.isAbsolute(configured) && !is_inside_directory(target, directory)) return undefined;
    return api.workspace.openTextDocument(api.Uri.file(target));
  }
  if (path.basename(document.uri.fsPath).toLowerCase() === "main.hpl") return document;
  const owner = folder?.uri.fsPath;
  const opened = api.workspace.textDocuments.filter(item => item.languageId === "hpl"
    && api.workspace.getWorkspaceFolder(item.uri)?.uri.fsPath === owner && has_main_function(item.getText()));
  if (opened.includes(document)) return document;
  if (previous) return api.workspace.openTextDocument(api.Uri.file(previous));
  if (opened.length === 1) return opened[0];
  if (!folder || opened.length > 1) return undefined;
  const files = await api.workspace.findFiles(new api.RelativePattern(folder, "**/*.hpl"), "**/{build,target,node_modules,.git}/**", 1000);
  const entries = [];
  for (const uri of files) {
    const candidate = await api.workspace.openTextDocument(uri);
    if (has_main_function(candidate.getText())) entries.push(candidate);
  }
  return entries.length === 1 ? entries[0] : undefined;
}

module.exports = { find_entry };
