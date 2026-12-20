const fs = require("node:fs");
const path = require("node:path");
const Module = require("node:module");

// ====== read_archive_file ====== //
function read_archive_file(archive, header, relative_path) {
  let entry = header.files;
  const segments = relative_path.split("/");
  for (const segment of segments) {
    entry = entry[segment];
    if (!entry) throw new Error(`Missing VS Code tool: ${relative_path}`);
    if (entry.files) entry = entry.files;
  }
  if (entry.unpacked) {
    return fs.readFileSync(path.join(archive.path + ".unpacked", relative_path));
  }
  const offset = archive.offset + Number(entry.offset);
  return archive.bytes.subarray(offset, offset + entry.size);
}

// ====== load_archive_module ====== //
function load_archive_module(archive, header, relative_path) {
  const source = read_archive_file(archive, header, relative_path);
  const loaded = new Module(relative_path, module);
  loaded.filename = path.join(path.dirname(archive.path), relative_path);
  loaded.paths = module.paths;
  loaded._compile(source.toString("utf8"), loaded.filename);
  return loaded.exports;
}

// ====== load_tokenizer ====== //
async function load_tokenizer(grammar_path) {
  const archive_path = process.env.HPL_VSCODE_ASAR;
  const bytes = fs.readFileSync(archive_path);
  const header = JSON.parse(bytes.toString("utf8", 16, 16 + bytes.readUInt32LE(12)));
  const archive = { path: archive_path, bytes, offset: 8 + bytes.readUInt32LE(4) };
  const textmate = load_archive_module(archive, header, "vscode-textmate/release/main.js");
  const oniguruma = load_archive_module(archive, header, "vscode-oniguruma/release/main.js");
  const wasm = read_archive_file(archive, header, "vscode-oniguruma/release/onig.wasm");
  const definition = JSON.parse(fs.readFileSync(grammar_path, "utf8"));
  await oniguruma.loadWASM(wasm.buffer.slice(wasm.byteOffset, wasm.byteOffset + wasm.byteLength));
  const registry = new textmate.Registry({
    onigLib: Promise.resolve({
      createOnigScanner: (patterns) => new oniguruma.OnigScanner(patterns),
      createOnigString: (source) => new oniguruma.OnigString(source)
    }),
    loadGrammar: async () => definition
  });
  const grammar = await registry.loadGrammar(definition.scopeName);
  return { grammar, registry };
}

module.exports = { load_tokenizer };
