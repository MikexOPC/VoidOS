// ====== read_local_issues ====== //
function read_local_issues(source) {
  const issues = [];
  const visible = source.replace(/\/\/[^\r\n]*|\/\*[\s\S]*?(?:\*\/|$)|"(?:\\.|[^"\\])*"/g,
    text => text.replace(/[^\r\n]/g, " "));
  for (const match of visible.matchAll(/\bpublic\s+Container\b/g)) {
    issues.push({ offset: match.index, length: match[0].length, code: "HPL-UI-COMPONENT",
      message: "Dichiara il componente con public component Nome { ... }." });
  }
  for (const match of visible.matchAll(/\b(?:width|height)\s*:\s*\d+(?:\.\d+)?%/g)) {
    issues.push({ offset: match.index, length: match[0].length, code: "HPL-UI-UNIT",
      message: "Dimensioni percentuali non supportate. Usa una dimensione in px o il layout automatico." });
  }
  return issues;
}

// ====== read_compiler_issues ====== //
function read_compiler_issues(output) {
  return [...output.matchAll(/HPLC_ERR (?:(?:L(\d+):(\d+)|EOF)\s+)?(E\d+)?\s*([^\r\n]+)/g)].map(match => ({
    line: Math.max(0, Number(match[1] || 1) - 1), column: Math.max(0, Number(match[2] || 1) - 1),
    code: match[3] || "HPLC_ERR", message: match[4]
  }));
}

module.exports = { read_local_issues, read_compiler_issues };
