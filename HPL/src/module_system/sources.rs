use crate::diagnostics::{Diagnostic, Span, render_diagnostic};
use std::path::PathBuf;

pub(super) struct SourceFile {
    pub path: PathBuf,
    pub text: String,
    pub offset: usize,
}

#[derive(Default)]
pub(super) struct SourceMap {
    pub files: Vec<SourceFile>,
    pub notes: Vec<(usize, String)>,
}

impl SourceMap {
    // ====== render_error ====== //
    pub fn render_error(&self, diagnostic: &Diagnostic) -> String {
        let identifier = self
            .files
            .partition_point(|file| file.offset <= diagnostic.span.start.byte_offset)
            .saturating_sub(1);
        let Some(file) = self.files.get(identifier) else {
            return String::new();
        };
        let mut local = diagnostic.clone();
        local.span.start.byte_offset = local.span.start.byte_offset.saturating_sub(file.offset);
        local.span.end.byte_offset = local.span.end.byte_offset.saturating_sub(file.offset);
        let mut rendered = render_diagnostic(&file.path.to_string_lossy(), &file.text, &local);
        for (_, note) in self
            .notes
            .iter()
            .filter(|(offset, _)| *offset == diagnostic.span.start.byte_offset)
        {
            rendered.push_str(note);
            rendered.push('\n');
        }
        rendered
    }
}

// ====== relocate_span ====== //
pub(super) fn relocate_span(span: &mut Span, offset: usize) {
    span.start.byte_offset += offset;
    span.end.byte_offset += offset;
}
