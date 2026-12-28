mod expressions;
mod functions;
mod statements;
mod symbols;
use super::{ProjectLimits, loading::LoadedModules};
use crate::abstract_syntax_tree::{Program, StructDeclaration};
use crate::integer_kind::IntegerKind;
use crate::module_system::sources::relocate_span;
use crate::semantic_analysis::ExpressionType;
use std::collections::BTreeMap;

pub(super) struct Relocation {
    pub module: usize,
    pub source_offset: usize,
    pub expression_offset: usize,
    pub statement_offset: usize,
}

// ====== link_modules ====== //
pub(super) fn link_modules(loaded: &mut LoadedModules, limits: ProjectLimits) -> Program {
    if !loaded.diagnostics.is_empty() || loaded.modules.is_empty() {
        return Program::default();
    }
    if loaded.modules.len() == 1 {
        return std::mem::take(&mut loaded.modules[0].program);
    }
    let declarations = symbols::collect_declarations(loaded);
    let mut output = Program::default();
    for module in loaded.order.clone() {
        let symbols = symbols::collect_symbols(
            loaded,
            &declarations,
            module,
            limits.parsing.maximum_errors.max(1),
        );
        if !loaded.diagnostics.is_empty() {
            return Program::default();
        }
        append_linked_module(loaded, &mut output, module, &symbols);
    }
    output
}

// ====== append_linked_module ====== //
fn append_linked_module(
    loaded: &mut LoadedModules,
    output: &mut Program,
    module: usize,
    symbols: &BTreeMap<String, usize>,
) {
    let relocation = Relocation {
        module,
        source_offset: loaded.sources.files[module].offset,
        expression_offset: output.expressions.len(),
        statement_offset: output.statements.len(),
    };
    append_module(
        std::mem::take(&mut loaded.modules[module].program),
        output,
        &relocation,
        symbols,
    );
}

// ====== append_module ====== //
fn append_module(
    program: Program,
    output: &mut Program,
    relocation: &Relocation,
    symbols: &BTreeMap<String, usize>,
) {
    for mut expression in program.expressions {
        expressions::relocate_expression(&mut expression, relocation, symbols);
        output.expressions.push(expression);
    }
    for mut statement in program.statements {
        statements::relocate_statement(&mut statement, relocation, symbols);
        output.statements.push(statement);
    }
    for mut function in program.functions {
        functions::relocate_function(&mut function, relocation, symbols);
        output.functions.push(function);
    }
    for mut declaration in program.structs {
        relocate_struct(&mut declaration, relocation, symbols);
        output.structs.push(declaration);
    }
    for mut declaration in program.enums {
        declaration.name = qualify_name(relocation.module, &declaration.name);
        relocate_span(&mut declaration.span, relocation.source_offset);
        for variant in &mut declaration.variants {
            relocate_span(&mut variant.span, relocation.source_offset);
        }
        output.enums.push(declaration);
    }
    output.global_variables.extend(
        program
            .global_variables
            .into_iter()
            .map(|identifier| identifier + relocation.statement_offset),
    );
}

// ====== relocate_struct ====== //
fn relocate_struct(
    declaration: &mut StructDeclaration,
    relocation: &Relocation,
    symbols: &BTreeMap<String, usize>,
) {
    declaration.name = qualify_name(relocation.module, &declaration.name);
    relocate_span(&mut declaration.span, relocation.source_offset);
    for field in &mut declaration.fields {
        qualify_type_name(&mut field.declared_type, symbols);
        relocate_span(&mut field.span, relocation.source_offset);
    }
}

// ====== qualify_name ====== //
fn qualify_name(module: usize, name: &str) -> String {
    format!("@{module}:{name}")
}

// ====== qualify_type_name ====== //
fn qualify_type_name(type_name: &mut String, symbols: &BTreeMap<String, usize>) {
    if let Some(inner) = ExpressionType::split_list_type(type_name) {
        let mut inner_owned = inner.to_owned();
        qualify_type_name(&mut inner_owned, symbols);
        *type_name = format!("list<{inner_owned}>");
        return;
    }
    if let Some(bracket) = type_name.find('[') {
        let mut base = type_name[..bracket].to_owned();
        let suffix = type_name[bracket..].to_owned();
        qualify_type_name(&mut base, symbols);
        *type_name = format!("{base}{suffix}");
        return;
    }
    if ExpressionType::classify_declared_type(type_name) != ExpressionType::Unresolved {
        return;
    }
    if let Some(&owner) = symbols.get(type_name.as_str()) {
        *type_name = qualify_name(owner, type_name);
    }
}

// ====== is_builtin ====== //
fn is_builtin(name: &str) -> bool {
    matches!(
        name,
        "print"
            | "getline"
            | "main"
            | "float"
            | "double"
            | "bool"
            | "buffer_new"
            | "buffer_len"
            | "buffer_get"
            | "buffer_set"
            | "buffer_copy"
            | "list_new"
            | "list_push"
            | "list_pop"
            | "list_len"
            | "ui_open"
            | "ui_frame"
            | "ui_clear"
            | "ui_rect"
            | "ui_button"
            | "ui_text"
            | "ui_text_int"
            | "ui_present"
            | "ui_close"
            | "ui_anim_init"
            | "ui_maximized_size"
            | "ui_anim_start"
            | "ui_anim_get"
            | "ui_width"
            | "ui_height"
            | "ui_shadow"
            | "ui_poll_key"
            | "ui_text_input"
            | "ui_input_get"
            | "ui_input_set"
            | "ui_input_focused"
            | "ui_clip_push"
            | "ui_clip_pop"
            | "ui_scroll_begin"
            | "ui_scroll_end"
            | "ui_scroll_get"
            | "ui_scroll_set"
            | "str_len"
            | "str_byte_at"
            | "str_slice"
            | "str_concat"
            | "int_to_str"
            | "arg_count"
            | "arg_get"
            | "file_exists"
            | "file_read"
            | "file_write"
            | "sys_exec"
    ) || IntegerKind::is_reserved_name(name)
}
