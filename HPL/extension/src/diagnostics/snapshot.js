const fs = require("node:fs/promises");
const path = require("node:path");
const { resolve_contained_path } = require("../path_safety");
const IMPORT_TOKENS = /\/\/[^\r\n]*|\/\*[\s\S]*?(?:\*\/|$)|(#use\s+"([^"\r\n]+)"[ \t]*;?)|"(?:\\.|[^"\\])*"/g;
const MAX_SNAPSHOT_FILES = 128;
const MAX_SNAPSHOT_BYTES = 8 * 1024 * 1024;

// ====== read_imports ====== //
function read_imports(source) {
  return [...source.matchAll(IMPORT_TOKENS)].filter(match => match[1]);
}

// ====== collect_sources ====== //
async function collect_sources(entry, documents, root) {
  const entry_path = path.resolve(entry);
  const boundary = path.resolve(root || path.dirname(entry_path));
  const buffers = new Map(documents.filter(document => document.uri.scheme === "file")
    .map(document => [path.resolve(document.uri.fsPath), document.getText()]));
  const sources = new Map();
  const pending = new Set([entry_path]);
  let total_bytes = 0;
  for (const filename of pending) {
    if (sources.has(filename)) continue;
    if (sources.size >= MAX_SNAPSHOT_FILES) {
      throw new Error(`Troppi file importati (limite ${MAX_SNAPSHOT_FILES}).`);
    }
    const source = buffers.has(filename) ? buffers.get(filename) : await fs.readFile(filename, "utf8");
    total_bytes += Buffer.byteLength(source, "utf8");
    if (total_bytes > MAX_SNAPSHOT_BYTES) {
      throw new Error(`Dimensione totale sorgenti oltre il limite (${MAX_SNAPSHOT_BYTES} byte).`);
    }
    sources.set(filename, source);
    for (const match of read_imports(source)) {
      const imported = resolve_contained_path(path.dirname(filename), match[2], boundary);
      if (!imported || pending.has(imported)) continue;
      try { if (!buffers.has(imported)) await fs.access(imported); pending.add(imported); }
      catch (error) { if (error.code !== "ENOENT") throw error; }
    }
  }
  return sources;
}

// ====== create_snapshot ====== //
async function create_snapshot(options) {
  const sources = await collect_sources(options.entry, options.documents, options.root);
  const directory = await fs.mkdtemp(path.join(options.toolchain, "build", "check_"));
  const names = new Map([...sources.keys()].map((filename, index) => [filename, `${index}_${path.basename(filename)}`]));
  try {
    for (const [filename, source] of sources) {
      const rewritten = rewrite_imports(filename, source, names);
      await fs.writeFile(path.join(directory, names.get(filename)), rewritten, "utf8");
    }
    return { directory, entry: path.join(directory, names.get(path.resolve(options.entry))) };
  } catch (error) { await remove_snapshot({ directory }); throw error; }
}

// ====== rewrite_imports ====== //
function rewrite_imports(filename, source, names) {
  let rewritten = source;
  for (const match of read_imports(source).reverse()) {
    const target = names.get(path.resolve(path.dirname(filename), match[2]));
    if (!target) continue;
    const replacement = match[0].replace(`"${match[2]}"`, `"${target}"`);
    rewritten = rewritten.slice(0, match.index) + replacement + rewritten.slice(match.index + match[0].length);
  }
  return rewritten;
}

// ====== remove_snapshot ====== //
async function remove_snapshot(snapshot) {
  await fs.rm(snapshot.directory, { recursive: true, force: true, maxRetries: 5, retryDelay: 100 });
}

module.exports = { create_snapshot, remove_snapshot, collect_sources };
