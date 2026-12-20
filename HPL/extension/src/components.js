const path = require("node:path");
const MAXIMUM_COMPONENT_IMPORTS = 64;

// ====== read_component_names ====== //
function read_component_names(source) {
  return [...source.matchAll(/^\s*public\s+component\s+([A-Za-z_][A-Za-z0-9_]*)\s*\{/gm)].map(match => match[1]);
}

// ====== read_component_documents ====== //
async function read_component_documents(document, api) {
  const documents = [document];
  if (document.uri.scheme && document.uri.scheme !== "file") return documents;
  const visited = new Set([document.uri.fsPath]);
  for (const current of documents) {
    const imports = [...current.getText().matchAll(/#use\s+"([^"\r\n]+\.hpl)"[ \t]*;?/g)];
    for (const match of imports) {
      const filename = path.resolve(path.dirname(current.uri.fsPath), match[1]);
      if (visited.has(filename) || visited.size >= MAXIMUM_COMPONENT_IMPORTS) continue;
      visited.add(filename);
      try { documents.push(await api.workspace.openTextDocument(api.Uri.file(filename))); }
      catch (error) { console.warn(`HPL componenti — ${error.message}`); }
    }
  }
  return documents;
}

// ====== create_component_items ====== //
async function create_component_items(document, api) {
  const documents = await read_component_documents(document, api);
  const names = new Set(documents.flatMap(source => read_component_names(source.getText())));
  return [...names].sort().map(name => {
    const item = new api.CompletionItem(name, api.CompletionItemKind.Class);
    item.detail = "Componente UI HPL";
    item.insertText = new api.SnippetString(`${name} \${1:istanza} {\n    $0\n}`);
    return item;
  });
}

// ====== register_component_completions ====== //
function register_component_completions(context, api) {
  const cache = new Map();
  const refresh = async document => {
    if (document.languageId !== "hpl") return;
    const version = document.version;
    const items = await create_component_items(document, api);
    if (document.version !== version) return;
    cache.set(document.uri.fsPath, items);
  };
  context.subscriptions.push(api.workspace.onDidOpenTextDocument(refresh));
  context.subscriptions.push(api.workspace.onDidChangeTextDocument(event => refresh(event.document)));
  for (const document of api.workspace.textDocuments) refresh(document);
  const provider = { provideCompletionItems: document => {
    const items = cache.get(document.uri.fsPath) || [];
    const names = new Set(items.map(item => item.label));
    return [...items, ...read_component_names(document.getText()).filter(name => !names.has(name)).map(name => {
      const item = new api.CompletionItem(name, api.CompletionItemKind.Class);
      item.insertText = new api.SnippetString(`${name} \${1:istanza} {\n    $0\n}`);
      return item;
    })];
  } };
  context.subscriptions.push(api.languages.registerCompletionItemProvider("hpl", provider));
}

module.exports = { register_component_completions, read_component_names, create_component_items };