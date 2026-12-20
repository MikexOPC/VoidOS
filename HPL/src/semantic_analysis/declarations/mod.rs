mod function_calls;
mod function_context;
mod struct_cycles;
mod struct_table;

pub(super) use function_calls::{FunctionSignatures, check_function_calls, is_deferred_call};
pub(super) use function_context::check_function_body;
pub(super) use struct_table::{StructTable, build_struct_table};
