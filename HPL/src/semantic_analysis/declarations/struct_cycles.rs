use super::struct_table::{StructTable, push_error};
use crate::diagnostics::{Diagnostic, SemanticError};
use crate::semantic_analysis::{ArrayElementType, ExpressionType, StructId};

const MAXIMUM_STRUCT_NESTING: usize = 32;

#[derive(Clone, Copy, PartialEq, Eq)]
enum VisitState {
    Unvisited,
    InProgress,
    Finished,
}

struct CycleSearch<'errors> {
    states: Vec<VisitState>,
    pending: Vec<(usize, usize)>,
    diagnostics: &'errors mut Vec<Diagnostic>,
    maximum_errors: usize,
}

// ====== break_cycles_and_derive_copy ====== //
pub(super) fn break_cycles_and_derive_copy(
    table: &mut StructTable<'_>,
    diagnostics: &mut Vec<Diagnostic>,
    maximum_errors: usize,
) {
    let mut search = CycleSearch {
        states: vec![VisitState::Unvisited; table.entries.len()],
        pending: Vec::new(),
        diagnostics,
        maximum_errors,
    };
    for root in 0..table.entries.len() {
        if search.states[root] == VisitState::Unvisited {
            search.run_from(root, table);
        }
    }
}

impl CycleSearch<'_> {
    // ====== run_from ====== //
    fn run_from(&mut self, root: usize, table: &mut StructTable<'_>) {
        self.states[root] = VisitState::InProgress;
        self.pending.push((root, 0));
        while let Some((node, field_index)) = self.pending.pop() {
            if field_index >= table.entries[node].fields.len() {
                self.finish_node(node, table);
                continue;
            }
            self.pending.push((node, field_index + 1));
            if let Some(target) =
                read_struct_dependency(table.entries[node].fields[field_index].field_type)
            {
                self.follow_edge(node, field_index, target, table);
            }
        }
    }

    // ====== follow_edge ====== //
    fn follow_edge(
        &mut self,
        node: usize,
        field_index: usize,
        target: StructId,
        table: &mut StructTable<'_>,
    ) {
        match self.states[target.0] {
            VisitState::Unvisited => {
                self.states[target.0] = VisitState::InProgress;
                self.pending.push((target.0, 0));
            }
            VisitState::InProgress => {
                let field = &mut table.entries[node].fields[field_index];
                push_error(
                    self.diagnostics,
                    self.maximum_errors,
                    SemanticError::RecursiveStruct,
                    field.span,
                );
                field.field_type = ExpressionType::Unresolved;
            }
            VisitState::Finished => {}
        }
    }

    // ====== derive_nesting_depth ====== //
    fn derive_nesting_depth(&mut self, node: usize, table: &mut StructTable<'_>) {
        let deepest = table.entries[node]
            .fields
            .iter()
            .filter_map(|field| {
                read_struct_dependency(field.field_type)
                    .map(|inner| table.entries[inner.0].nesting_depth)
            })
            .max()
            .unwrap_or(0);
        table.entries[node].nesting_depth = deepest + 1;
        if deepest + 1 > MAXIMUM_STRUCT_NESTING {
            let span = table.entries[node].fields[0].span;
            let error = SemanticError::StructNestingLimit;
            push_error(self.diagnostics, self.maximum_errors, error, span);
            table.entries[node].nesting_depth = 1;
        }
    }

    // ====== finish_node ====== //
    fn finish_node(&mut self, node: usize, table: &mut StructTable<'_>) {
        self.derive_nesting_depth(node, table);
        let is_copyable = table.entries[node]
            .fields
            .iter()
            .all(|field| table.is_copyable_type(field.field_type));
        table.entries[node].is_copyable = is_copyable;
        self.states[node] = VisitState::Finished;
    }
}

// ====== read_struct_dependency ====== //
fn read_struct_dependency(field_type: ExpressionType) -> Option<StructId> {
    match field_type {
        ExpressionType::Struct(target)
        | ExpressionType::Array {
            element: ArrayElementType::Struct(target),
            ..
        } => Some(target),
        _ => None,
    }
}
