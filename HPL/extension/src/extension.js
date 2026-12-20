const vscode = require("vscode");
const { register_source_index } = require("./completions/source_index");
const { register_diagnostics } = require("./diagnostics/controller");
const path = require("node:path");
const { create_general_items, create_inline_property_items } = require("./completions/general");
const { register_preview } = require("./preview");
const { create_color_provider } = require("./colors");
const { register_component_completions } = require("./components");
const { HPLS_PROPERTIES, HPL_BUILTINS, HOVER_DOCS } = require("./completion_catalog");
const { resolve_contained_path } = require("./path_safety");

// ====== collect_hpl_ids ====== //
function collect_hpl_ids(document, index) {
  const names = new Set();
  for (const [filename, source] of index) {
    if (path.dirname(filename) !== path.dirname(document.uri.fsPath)) continue;
    for (const match of source.matchAll(/\b[A-Z][A-Za-z0-9_]*\s+([A-Za-z_][A-Za-z0-9_]*)\s*\{/g)) names.add(match[1]);
  }
  return [...names];
}

// ====== collect_hpls_animations ====== //
function collect_hpls_animations(document, index) {
  const names = new Set();
  const base_dir = path.dirname(document.uri.fsPath);
  for (const match of document.getText().matchAll(/#use\s+"([^"\r\n]+\.hpls)"[ \t]*;?/g)) {
    const target = resolve_contained_path(base_dir, match[1], base_dir);
    if (!target) continue;
    const source = index.get(target) || "";
    for (const animation of source.matchAll(/\banimation\s+([A-Za-z_][A-Za-z0-9_]*)\s*\{/g)) names.add(animation[1]);
  }
  return [...names];
}

// ====== create_hpls_completion_provider ====== //
function create_hpls_completion_provider(index) {
  return {
    provideCompletionItems(document, position) {
      const linePrefix = document.lineAt(position).text.slice(0, position.character);
      if (linePrefix.endsWith("#") || /#[A-Za-z0-9_]*$/.test(linePrefix)) {
        return collect_hpl_ids(document, index).map((id) => {
          const item = new vscode.CompletionItem(`#${id}`, vscode.CompletionItemKind.Reference);
          item.insertText = linePrefix.endsWith("#") ? id : `#${id}`;
          item.detail = "ID componente da file .hpl";
          return item;
        });
      }
      if (linePrefix.includes("direction:")) {
        return ["row;", "column;"].map((v) => new vscode.CompletionItem(v, vscode.CompletionItemKind.Value));
      }
      const items = HPLS_PROPERTIES.map((prop) => {
        const item = new vscode.CompletionItem(prop.name, vscode.CompletionItemKind.Property);
        item.insertText = prop.insert;
        item.documentation = new vscode.MarkdownString(prop.doc);
        return item;
      });
      const animItem = new vscode.CompletionItem("animation", vscode.CompletionItemKind.Keyword);
      animItem.insertText = new vscode.SnippetString("animation ${1:nome} {\n    duration: ${2:250}ms;\n    ${3:width}: ${4:0}px;\n}");
      animItem.documentation = new vscode.MarkdownString("Blocco animazione ease-out per questo componente.");
      items.push(animItem);
      return items;
    }
  };
}

// ====== create_hpl_completion_provider ====== //
function create_hpl_completion_provider(index) {
  const general = [...create_general_items(vscode), ...create_inline_property_items(vscode)];
  return {
    provideCompletionItems(document, position) {
      const linePrefix = document.lineAt(position).text.slice(0, position.character);
      if (/animation\s*:\s*[A-Za-z0-9_]*$/.test(linePrefix)) {
        return collect_hpls_animations(document, index).map((name) => {
          const item = new vscode.CompletionItem(`${name}()`, vscode.CompletionItemKind.Method);
          item.insertText = `${name}();`;
          item.detail = "Animazione definita in .hpls";
          return item;
        });
      }
      const items = HPL_BUILTINS.map((b) => {
        const item = new vscode.CompletionItem(b.name, vscode.CompletionItemKind.Function);
        item.detail = b.detail;
        item.documentation = new vscode.MarkdownString(b.doc);
        return item;
      });
      for (const name of collect_hpls_animations(document, index)) {
        const item = new vscode.CompletionItem(`${name}()`, vscode.CompletionItemKind.Method);
        item.insertText = `${name}();`;
        item.detail = "Animazione definita in .hpls";
        items.push(item);
      }
      return [...items, ...general];
    }
  };
}

// ====== create_hover_provider ====== //
function create_hover_provider() {
  return {
    provideHover(document, position) {
      const range = document.getWordRangeAtPosition(position, /[A-Za-z_][A-Za-z0-9_]*/);
      if (!range) return null;
      const word = document.getText(range);
      const doc = HOVER_DOCS.get(word);
      return doc ? new vscode.Hover(new vscode.MarkdownString(doc), range) : null;
    }
  };
}

// ====== activate ====== //
function activate(context) {
  const index = register_source_index(context, vscode);
  register_diagnostics(context, vscode);
  register_preview(context, vscode);
  register_component_completions(context, vscode);
  const colorProvider = create_color_provider(vscode);
  const hoverProvider = create_hover_provider();
  context.subscriptions.push(
    vscode.languages.registerColorProvider(["hpl", "hpls"], colorProvider),
    vscode.languages.registerHoverProvider(["hpl", "hpls"], hoverProvider),
    vscode.languages.registerCompletionItemProvider("hpls", create_hpls_completion_provider(index), "#", ":", " "),
    vscode.languages.registerCompletionItemProvider("hpl", create_hpl_completion_provider(index), ":", " ")
  );
}

// ====== deactivate ====== //
function deactivate() {}

module.exports = { activate, deactivate };
