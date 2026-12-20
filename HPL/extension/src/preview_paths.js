const fs = require("node:fs");
const path = require("node:path");
const { is_inside_directory, has_main_function } = require("./path_safety");

// ====== is_toolchain ====== //
function is_toolchain(directory) {
  return Boolean(directory) && fs.existsSync(path.join(directory, "self_host", "runtime", "runtime_min.c"))
    && fs.existsSync(path.join(directory, "build", "hplc_self.exe"));
}

// ====== find_toolchain ====== //
function find_toolchain(candidates) {
  for (const candidate of candidates.filter(Boolean)) {
    let directory = path.resolve(candidate);
    while (true) {
      if (is_toolchain(directory)) return directory;
      const parent = path.dirname(directory);
      if (parent === directory) break;
      directory = parent;
    }
  }
  return undefined;
}

// ====== resolve_toolchain ====== //
async function resolve_toolchain(context, api, resource) {
  const configuration = api.workspace.getConfiguration("hpl", resource);
  const candidates = [configuration.get("toolchainPath"), process.env.HPL_HOME, context.extensionPath];
  candidates.push(...(api.workspace.workspaceFolders || []).map(folder => folder.uri.fsPath));
  const detected = find_toolchain(candidates);
  if (detected) return detected;
  const selected = await api.window.showOpenDialog({ canSelectFiles: false, canSelectFolders: true,
    canSelectMany: false, openLabel: "Seleziona toolchain HPL", title: "Cartella con build/hplc_self.exe e self_host/runtime/runtime_min.c" });
  if (!selected?.length) return undefined;
  const directory = selected[0].fsPath;
  if (!is_toolchain(directory)) throw new Error("Toolchain incompleta. Esegui scripts/bootstrap.ps1 nella cartella HPL.");
  await configuration.update("toolchainPath", directory, api.ConfigurationTarget.Global);
  return directory;
}

// ====== resolve_entry ====== //
async function resolve_entry(api, resource) {
  const configured = api.workspace.getConfiguration("hpl", resource).get("preview.entry");
  if (configured) {
    const folder = api.workspace.getWorkspaceFolder(resource)?.uri.fsPath || path.dirname(resource.fsPath);
    const target = path.resolve(folder, configured);
    if (!path.isAbsolute(configured) && !is_inside_directory(target, folder)) {
      throw new Error("hpl.preview.entry relativo deve restare dentro il workspace.");
    }
    return api.Uri.file(target);
  }
  const document = await api.workspace.openTextDocument(resource);
  if (document.languageId === "hpl" && has_main_function(document.getText())) return resource;
  const folder = api.workspace.getWorkspaceFolder(resource);
  const pattern = folder ? new api.RelativePattern(folder, "**/*.hpl") : "**/*.hpl";
  const sources = await api.workspace.findFiles(pattern, "**/{.git,node_modules,target,build}/**", 1000);
  const candidates = [];
  for (const uri of sources) {
    const source = await api.workspace.openTextDocument(uri);
    if (has_main_function(source.getText())) candidates.push(uri);
  }
  const adjacent = api.Uri.file(path.join(path.dirname(resource.fsPath), "main.hpl"));
  if (fs.existsSync(adjacent.fsPath) && !candidates.some(candidate => candidate.fsPath === adjacent.fsPath)) {
    const source = await api.workspace.openTextDocument(adjacent);
    if (has_main_function(source.getText())) candidates.unshift(adjacent);
  }
  if (candidates.length === 1) return candidates[0];
  const items = candidates.map(uri => ({ label: api.workspace.asRelativePath(uri), uri }));
  if (items.length) return (await api.window.showQuickPick(items, { placeHolder: "Scegli il main.hpl della preview" }))?.uri;
  return (await api.window.showOpenDialog({ canSelectMany: false, filters: { HPL: ["hpl"] }, openLabel: "Apri main HPL" }))?.[0];
}

module.exports = { find_toolchain, resolve_toolchain, resolve_entry };
