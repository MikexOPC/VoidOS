const snippets = require("../../snippets/hpl.json");
const { HPLS_PROPERTIES } = require("../completion_catalog");
const KEYWORDS = ["public", "component", "const", "let", "return", "if", "else", "while", "for", "break", "continue", "when", "true", "false"];
const TYPES = ["int", "i8", "u8", "i16", "u16", "i32", "u32", "i64", "u64", "bool", "string", "char", "float", "double", "buffer", "list", "void"];
const TEXT_PROPERTIES = [
  { name: "text", insert: 'text: "${1:Testo}";' },
  { name: "text_color", insert: "text_color: #${1:FFFFFF};" },
  { name: "text_size", insert: "text_size: ${1:16}px;" },
  { name: "text_font", insert: 'text_font: "${1:Segoe UI}";' },
  { name: "text_align", insert: "text_align: ${1|left,center,right|};" }
];

// ====== create_general_items ====== //
function create_general_items(api) {
  const items = KEYWORDS.map(word => new api.CompletionItem(word, api.CompletionItemKind.Keyword));
  items.push(...TYPES.map(word => new api.CompletionItem(word, api.CompletionItemKind.TypeParameter)));
  for (const snippet of Object.values(snippets)) {
    const item = new api.CompletionItem(snippet.prefix, api.CompletionItemKind.Snippet);
    item.insertText = new api.SnippetString(snippet.body.join("\n"));
    item.documentation = snippet.description;
    items.push(item);
  }
  return items;
}

// ====== create_inline_property_items ====== //
function create_inline_property_items(api) {
  return [...HPLS_PROPERTIES, ...TEXT_PROPERTIES].filter(property => property.name !== "duration").map(property => {
    const item = new api.CompletionItem(property.name, api.CompletionItemKind.Property);
    item.insertText = new api.SnippetString(property.insert);
    item.detail = "Proprietà UI HPL";
    item.documentation = property.doc;
    return item;
  });
}

module.exports = { create_general_items, create_inline_property_items };
