use super::{Relocation, is_builtin, qualify_name, qualify_type_name, relocate_span};
use crate::abstract_syntax_tree::Function;
use std::collections::BTreeMap;

// ====== relocate_function ====== //
pub(super) fn relocate_function(
    function: &mut Function,
    relocation: &Relocation,
    symbols: &BTreeMap<String, usize>,
) {
    if !is_builtin(&function.name) {
        function.name = qualify_name(relocation.module, &function.name);
    }
    qualify_type_name(&mut function.return_type, symbols);
    relocate_span(&mut function.span, relocation.source_offset);
    function.body += relocation.statement_offset;
    for parameter in &mut function.parameters {
        parameter.name = qualify_name(relocation.module, &parameter.name);
        qualify_type_name(&mut parameter.declared_type, symbols);
        relocate_span(&mut parameter.span, relocation.source_offset);
    }
}
