mod building;
mod checking;
mod execution;
mod lowering;
mod parsing;
use crate::diagnostics::render_diagnostic;
use crate::lexer::lex_source;
use crate::source_reader::{SourceLimits, read_source};
use building::execute_build;
use checking::execute_check;
use execution::{execute_ir_run, execute_run};
use lowering::execute_lowering;
use parsing::execute_parser;
use std::ffi::OsString;
use std::io::{self, Write};
use std::path::Path;
use std::process::ExitCode;

const HELP_TEXT: &str = "HPL (Hardware Programming Language)\nUso: hplc lex <file>\n     hplc parse <file>\n     hplc check <file>\n     hplc ir <file>\n     hplc build [--emit-llvm] [--no-opt] [-o <output>] <file>\n     hplc run [--max-steps N] [--max-calls N] <file>\n     hplc run-ir [--max-steps N] [--max-calls N] <file>\n     hplc --help\n     hplc --version\nIr mostra la rappresentazione intermedia tipizzata senza eseguire il programma.\nBuild genera LLVM IR (.ll) e compila un eseguibile nativo tramite clang/LLVM (interi, float, double, char, string, enum/when, struct, array, buffer, list<T>, stdlib v0.1, UI .hpls).\nRun-ir esegue la rappresentazione intermedia (inclusi float, double, char, enum/when, buffer, list<T>, struct e array); run mantiene l'interprete AST.\nRun esegue bool, interi (int=i32, i8, u8, i16, u16, i32, u32, i64, u64) e string con funzioni, cicli, print e getline.\n--max-steps e --max-calls cambiano i limiti di azioni (default 1000000) e di chiamate attive (default 128).\nIl valore restituito da main (da 0 a 255) diventa il codice di uscita di run, run-ir e build; errori danno 1.\nCheck, ir, build, run e run-ir seguono #use; lex e parse leggono un solo file.\n";
const ARGUMENT_ERROR: &str = "Argomenti non validi. Usa --help.\n";
const VERSION_TEXT: &str = concat!("hplc ", env!("CARGO_PKG_VERSION"), "\n");

// ====== execute_command ====== //
pub fn execute_command(mut arguments: impl Iterator<Item = OsString>) -> io::Result<ExitCode> {
    let Some(command) = arguments.next() else {
        return write_help().map(exit_code_for);
    };
    let remaining: Vec<OsString> = arguments.collect();
    match (command.to_str(), remaining.as_slice()) {
        (Some("build"), options) => execute_build(options),
        (Some("run"), options) => execute_run(options),
        (Some("run-ir"), options) => execute_ir_run(options),
        (Some("--help"), []) => write_help().map(exit_code_for),
        (Some("--version"), []) => write_version().map(exit_code_for),
        (Some("lex"), [file_name]) => execute_lexer(Path::new(file_name)).map(exit_code_for),
        (Some("parse"), [file_name]) => execute_parser(Path::new(file_name)).map(exit_code_for),
        (Some("check"), [file_name]) => execute_check(Path::new(file_name)).map(exit_code_for),
        (Some("ir"), [file_name]) => execute_lowering(Path::new(file_name)).map(exit_code_for),
        _ => write_argument_error().map(exit_code_for),
    }
}

// ====== exit_code_for ====== //
fn exit_code_for(is_success: bool) -> ExitCode {
    if is_success {
        ExitCode::SUCCESS
    } else {
        ExitCode::FAILURE
    }
}

// ====== write_version ====== //
fn write_version() -> io::Result<bool> {
    io::stdout().lock().write_all(VERSION_TEXT.as_bytes())?;
    Ok(true)
}

// ====== write_help ====== //
fn write_help() -> io::Result<bool> {
    io::stdout().lock().write_all(HELP_TEXT.as_bytes())?;
    Ok(true)
}

// ====== write_argument_error ====== //
fn write_argument_error() -> io::Result<bool> {
    io::stderr().lock().write_all(ARGUMENT_ERROR.as_bytes())?;
    Ok(false)
}

// ====== execute_lexer ====== //
fn execute_lexer(path: &Path) -> io::Result<bool> {
    let limits = SourceLimits::default();
    let file_name = path.to_string_lossy();
    let source = match read_source(path, limits) {
        Ok(source) => source,
        Err(diagnostic) => {
            io::stderr()
                .lock()
                .write_all(render_diagnostic(&file_name, "", &diagnostic).as_bytes())?;
            return Ok(false);
        }
    };
    let report = lex_source(&source, limits);
    let mut output = io::stdout().lock();
    for token in &report.tokens {
        writeln!(
            output,
            "{}:{} {:?} {:?}",
            token.span.start.line_number,
            token.span.start.column_number,
            token.kind,
            token.read_text(&source)
        )?;
    }
    let mut error_output = io::stderr().lock();
    for diagnostic in &report.diagnostics {
        error_output.write_all(render_diagnostic(&file_name, &source, diagnostic).as_bytes())?;
    }
    Ok(report.diagnostics.is_empty())
}
