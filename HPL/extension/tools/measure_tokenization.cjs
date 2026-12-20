const path = require("node:path");
const assert = require("node:assert/strict");
const { performance } = require("node:perf_hooks");
const { load_tokenizer } = require("./load_tokenizer.cjs");
const COUNTS = [100, 1000, 10000];
const SOURCE_LINE = 'int risultato = somma(20, 22); print("%d\\n", risultato);';
const REPETITIONS = 5;

// ====== measure_lines ====== //
function measure_lines(grammar, count) {
  const started = performance.now();
  for (let repetition = 0; repetition < REPETITIONS; repetition++) {
    let state;
    for (let line = 0; line < count; line++) {
      const report = grammar.tokenizeLine(SOURCE_LINE, state);
      assert.ok(report.tokens.some((token) => token.scopes.includes("storage.type.hpl")));
      state = report.ruleStack;
    }
  }
  return Math.round((performance.now() - started) * 1000);
}

// ====== main ====== //
async function main() {
  const grammar_path = process.argv[2] || path.join(__dirname, "../syntaxes/hpl_language.json");
  const tokenizer = await load_tokenizer(grammar_path);
  measure_lines(tokenizer.grammar, 100);
  process.stdout.write("lines,repetitions,tokenize_microseconds\n");
  for (const count of COUNTS) {
    process.stdout.write(`${count},${REPETITIONS},${measure_lines(tokenizer.grammar, count)}\n`);
  }
  tokenizer.registry.dispose();
}

main().catch((error) => { process.stderr.write(`${error.stack}\n`); process.exitCode = 1; });
