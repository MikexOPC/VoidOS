const path = require("node:path");

const STRIP_MAIN_NOISE = /\/\/[^\r\n]*|\/\*[\s\S]*?(?:\*\/|$)|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'/g;

// ====== normalize_for_compare ====== //
function normalize_for_compare(value) {
  const resolved = path.resolve(value);
  return process.platform === "win32" ? resolved.toLowerCase() : resolved;
}

// ====== is_inside_directory ====== //
function is_inside_directory(target, root) {
  if (!target || !root || target.includes("\0") || root.includes("\0")) return false;
  const rel = path.relative(normalize_for_compare(root), normalize_for_compare(target));
  return rel === "" || (!rel.startsWith("..") && !path.isAbsolute(rel));
}

// ====== resolve_contained_path ====== //
function resolve_contained_path(base_dir, relative_path, root) {
  if (!base_dir || !relative_path || relative_path.includes("\0")) return undefined;
  const resolved = path.resolve(base_dir, relative_path);
  return is_inside_directory(resolved, root || base_dir) ? resolved : undefined;
}

// ====== has_main_function ====== //
function has_main_function(source) {
  if (typeof source !== "string") return false;
  const stripped = source.replace(STRIP_MAIN_NOISE, " ");
  return /\bmain\s*\([^)]*\)\s*\{/.test(stripped);
}

module.exports = { is_inside_directory, resolve_contained_path, has_main_function };
