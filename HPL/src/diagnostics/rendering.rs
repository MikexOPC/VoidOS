use super::Diagnostic;

// ====== render_diagnostic ====== //
pub fn render_diagnostic(file_name: &str, source: &str, diagnostic: &Diagnostic) -> String {
    let (code, message, suggestion) = diagnostic.kind.describe_error();
    let position = diagnostic.span.start;
    let header = format!(
        "{file_name}:{}:{}: errore[{code}]: {message}",
        position.line_number, position.column_number
    );
    let Some(prefix) = source.get(..position.byte_offset) else {
        return format!("{header}\nSuggerimento: {suggestion}\n");
    };
    let line_start = prefix.rfind(['\r', '\n']).map_or(0, |offset| offset + 1);
    let line_text = source[line_start..]
        .split(['\r', '\n'])
        .next()
        .unwrap_or("");
    let marker = " ".repeat(position.column_number.saturating_sub(1));
    format!("{header}\n{line_text}\n{marker}^\nSuggerimento: {suggestion}\n")
}
