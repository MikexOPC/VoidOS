use crate::diagnostics::{Diagnostic, render_diagnostic};
use crate::parser::{ParseLimits, parse_source};
use crate::source_reader::read_source;
use std::io::{self, Write};
use std::path::Path;

// ====== execute_parser ====== //
pub(super) fn execute_parser(path: &Path) -> io::Result<bool> {
    let limits = ParseLimits::default();
    let file_name = path.to_string_lossy();
    let source = match read_source(path, limits.source) {
        Ok(source) => source,
        Err(diagnostic) => {
            write_diagnostics(&file_name, "", &[diagnostic])?;
            return Ok(false);
        }
    };
    let report = parse_source(&source, limits);
    if !report.diagnostics.is_empty() {
        write_diagnostics(&file_name, &source, &report.diagnostics)?;
        return Ok(false);
    }
    writeln!(io::stdout().lock(), "{:#?}", report.program)?;
    Ok(true)
}

// ====== write_diagnostics ====== //
fn write_diagnostics(file_name: &str, source: &str, diagnostics: &[Diagnostic]) -> io::Result<()> {
    let mut output = io::stderr().lock();
    for diagnostic in diagnostics {
        output.write_all(render_diagnostic(file_name, source, diagnostic).as_bytes())?;
    }
    Ok(())
}
