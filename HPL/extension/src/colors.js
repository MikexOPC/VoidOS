const COLOR_TOKENS = /\/\/[^\r\n]*|\/\*[\s\S]*?(?:\*\/|$)|"(?:\\.|[^"\\])*(?:"|$)|\b(?:background|color|border_color|text_color)\s*:\s*#([0-9A-Fa-f]{6})\b/g;

// ====== read_document_colors ====== //
function read_document_colors(document, api) {
  const colors = [];
  for (const match of document.getText().matchAll(COLOR_TOKENS)) {
    if (!match[1]) continue;
    const hex = match[1];
    const start = match.index + match[0].lastIndexOf("#");
    const range = new api.Range(document.positionAt(start), document.positionAt(start + 7));
    const channels = [0, 2, 4].map(offset => parseInt(hex.slice(offset, offset + 2), 16) / 255);
    colors.push(new api.ColorInformation(range, new api.Color(...channels, 1)));
  }
  return colors;
}

// ====== format_color ====== //
function format_color(color, api) {
  const channels = [color.red, color.green, color.blue].map(channel =>
    Math.round(Math.max(0, Math.min(1, channel)) * 255).toString(16).padStart(2, "0").toUpperCase());
  return [new api.ColorPresentation(`#${channels.join("")}`)];
}

// ====== create_color_provider ====== //
function create_color_provider(api) {
  return {
    provideDocumentColors: document => read_document_colors(document, api),
    provideColorPresentations: color => format_color(color, api)
  };
}

module.exports = { create_color_provider };
