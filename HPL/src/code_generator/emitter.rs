use super::types::{create_error, format_llvm_string_bytes, read_llvm_type, read_zero_literal};
use crate::diagnostics::{CodegenError, Diagnostic, Position, Span};
use crate::intermediate_representation::control_flow::ControlFlowProgram;
use crate::intermediate_representation::{BindingOwner, IntermediateProgram, PrimitiveType};
use std::collections::{BTreeMap, BTreeSet};
use std::fmt::Write;

pub(super) struct LlvmEmitter<'program> {
    pub program: &'program IntermediateProgram,
    pub flow: &'program ControlFlowProgram,
    pub body: String,
    pub strings: Vec<String>,
    pub string_ids: BTreeMap<String, usize>,
    pub intrinsics: BTreeSet<String>,
    pub borrowed_temps: Vec<bool>,
    pub next_register: usize,
    pub next_label: usize,
}

impl<'program> LlvmEmitter<'program> {
    // ====== new ====== //
    pub fn new(program: &'program IntermediateProgram, flow: &'program ControlFlowProgram) -> Self {
        Self {
            program,
            flow,
            body: String::new(),
            strings: Vec::new(),
            string_ids: BTreeMap::new(),
            intrinsics: BTreeSet::new(),
            borrowed_temps: Vec::new(),
            next_register: 0,
            next_label: 0,
        }
    }

    // ====== emit_module ====== //
    pub fn emit_module(&mut self) -> Result<String, Diagnostic> {
        let entry = self.find_entry_function()?;
        self.emit_global_initializer()?;
        for function_index in 0..self.program.functions.len() {
            self.emit_user_function(function_index)?;
        }
        self.emit_c_main(entry);
        self.assemble_module()
    }

    // ====== find_entry_function ====== //
    fn find_entry_function(&self) -> Result<usize, Diagnostic> {
        let mut entry = None;
        for (index, function) in self.program.functions.iter().enumerate() {
            if function.is_entry_point {
                entry = Some(index);
            }
        }
        entry.ok_or_else(|| {
            create_error(CodegenError::MissingMain, Span::point(Position::default()))
        })
    }

    // ====== intern_string ====== //
    pub fn intern_string(&mut self, text: &str) -> usize {
        if let Some(&identifier) = self.string_ids.get(text) {
            return identifier;
        }
        let identifier = self.strings.len();
        self.strings.push(text.to_owned());
        self.string_ids.insert(text.to_owned(), identifier);
        identifier
    }

    // ====== register_overflow_intrinsic ====== //
    pub fn register_overflow_intrinsic(&mut self, name: &str, llvm_type: &str) {
        let declaration = format!("declare {{{llvm_type}, i1}} @{name}({llvm_type}, {llvm_type})");
        self.intrinsics.insert(declaration);
    }

    // ====== next_value ====== //
    pub fn next_value(&mut self) -> String {
        let id = self.next_register;
        self.next_register += 1;
        format!("%v{id}")
    }

    // ====== next_block ====== //
    pub fn next_block(&mut self, prefix: &str) -> String {
        let id = self.next_label;
        self.next_label += 1;
        format!("{prefix}_{id}")
    }

    // ====== emit_c_main ====== //
    fn emit_c_main(&mut self, entry: usize) {
        let _ = writeln!(self.body, "define i32 @main(i32 %argc, ptr %argv) {{");
        let _ = writeln!(self.body, "entry:");
        let _ = writeln!(
            self.body,
            "  call void @hpl_args_init(i32 %argc, ptr %argv)"
        );
        let _ = writeln!(self.body, "  call void @hpl_init_globals()");
        let _ = writeln!(self.body, "  %res = call i32 @hpl_fn_{entry}()");
        let _ = writeln!(self.body, "  %too_low = icmp slt i32 %res, 0");
        let _ = writeln!(self.body, "  %too_high = icmp sgt i32 %res, 255");
        let _ = writeln!(self.body, "  %bad = or i1 %too_low, %too_high");
        let _ = writeln!(self.body, "  br i1 %bad, label %trap, label %ok");
        let _ = writeln!(self.body, "trap:");
        let _ = writeln!(self.body, "  call void @hpl_trap()");
        let _ = writeln!(self.body, "  unreachable");
        let _ = writeln!(self.body, "ok:");
        let _ = writeln!(self.body, "  ret i32 %res");
        let _ = writeln!(self.body, "}}\n");
    }

    // ====== assemble_module ====== //
    fn assemble_module(&self) -> Result<String, Diagnostic> {
        let mut output = String::with_capacity(self.body.len() + 1024);
        let _ = writeln!(output, "; HPL LLVM IR (backend v1)");
        let _ = writeln!(output, "%hpl.buffer = type {{ ptr, i32 }}");
        let _ = writeln!(output, "%hpl.list = type {{ ptr, i32, i32 }}");
        let _ = writeln!(output, "%hpl.string = type {{ ptr, ptr }}");
        let _ = writeln!(output, "declare i32 @printf(ptr, ...)");
        let _ = writeln!(output, "declare i32 @strcmp(ptr, ptr)");
        let _ = writeln!(output, "declare void @exit(i32)");
        let _ = writeln!(output, "declare void @hpl_buffer_new(ptr, i32)");
        let _ = writeln!(output, "declare i32 @hpl_buffer_len(ptr)");
        let _ = writeln!(output, "declare i8 @hpl_buffer_get(ptr, i32)");
        let _ = writeln!(output, "declare void @hpl_buffer_set(ptr, i32, i8)");
        let _ = writeln!(output, "declare void @hpl_buffer_copy(ptr, ptr)");
        let _ = writeln!(output, "declare void @hpl_buffer_free(ptr)");
        let _ = writeln!(output, "declare void @hpl_list_new(ptr)");
        let _ = writeln!(output, "declare i32 @hpl_list_len(ptr)");
        let _ = writeln!(output, "declare ptr @hpl_list_push_slot(ptr, i64)");
        let _ = writeln!(output, "declare ptr @hpl_list_elem_ptr(ptr, i32, i64)");
        let _ = writeln!(output, "declare ptr @hpl_list_pop_ptr(ptr, i64)");
        let _ = writeln!(output, "declare void @hpl_list_free(ptr, i64)");
        let _ = writeln!(output, "declare void @hpl_string_retain(ptr)");
        let _ = writeln!(output, "declare void @hpl_string_release(ptr)");
        let _ = writeln!(output, "declare void @hpl_getline(ptr)");
        let _ = writeln!(output, "declare i64 @hpl_parse_signed(ptr, i64, i64)");
        let _ = writeln!(output, "declare i64 @hpl_parse_unsigned(ptr, i64)");
        let _ = writeln!(output, "declare void @hpl_char_to_utf8(i32, ptr)");
        let _ = writeln!(output, "declare i64 @hpl_f64_to_signed(double, i64, i64)");
        let _ = writeln!(output, "declare i64 @hpl_f64_to_unsigned(double, i64)");
        let _ = writeln!(output, "declare void @hpl_args_init(i32, ptr)");
        let _ = writeln!(output, "declare i32 @hpl_str_len(ptr)");
        let _ = writeln!(output, "declare i8 @hpl_str_byte_at(ptr, i32)");
        let _ = writeln!(output, "declare void @hpl_str_slice(ptr, ptr, i32, i32)");
        let _ = writeln!(output, "declare void @hpl_str_concat(ptr, ptr, ptr)");
        let _ = writeln!(output, "declare void @hpl_int_to_str(ptr, i32)");
        let _ = writeln!(output, "declare i32 @hpl_arg_count()");
        let _ = writeln!(output, "declare void @hpl_arg_get(ptr, i32)");
        let _ = writeln!(output, "declare i32 @hpl_file_exists(ptr)");
        let _ = writeln!(output, "declare void @hpl_file_read(ptr, ptr)");
        let _ = writeln!(output, "declare i32 @hpl_file_write(ptr, ptr)");
        let _ = writeln!(output, "declare i32 @hpl_sys_exec(ptr)");
        if self.body.contains("@hpl_ui_") {
            let _ = writeln!(output, "declare void @hpl_ui_open(ptr, i32, i32)");
            let _ = writeln!(output, "declare i32 @hpl_ui_frame()");
            let _ = writeln!(output, "declare void @hpl_ui_clear(i32)");
            let _ = writeln!(
                output,
                "declare void @hpl_ui_rect(i32, i32, i32, i32, i32, i32, i32, i32)"
            );
            let _ = writeln!(
                output,
                "declare i32 @hpl_ui_button(i32, i32, i32, i32, i32, i32, i32, i32, i32, i32, i32)"
            );
            let _ = writeln!(
                output,
                "declare void @hpl_ui_text(i32, i32, i32, i32, ptr, i32, i32, ptr, i32, i32)"
            );
            let _ = writeln!(
                output,
                "declare void @hpl_ui_text_int(i32, i32, i32, i32, ptr, i32, i32, i32, ptr, i32, i32)"
            );
            let _ = writeln!(output, "declare void @hpl_ui_present()");
            let _ = writeln!(output, "declare void @hpl_ui_close()");
            let _ = writeln!(output, "declare void @hpl_ui_anim_init(i32, i32)");
            let _ = writeln!(output, "declare void @hpl_ui_maximized_size(i32, i32)");
            let _ = writeln!(output, "declare void @hpl_ui_anim_start(i32, i32, i32)");
            let _ = writeln!(output, "declare i32 @hpl_ui_anim_get(i32)");
            let _ = writeln!(output, "declare i32 @hpl_ui_width()");
            let _ = writeln!(output, "declare i32 @hpl_ui_height()");
            let _ = writeln!(
                output,
                "declare void @hpl_ui_shadow(i32, i32, i32, i32, i32, i32)"
            );
            let _ = writeln!(output, "declare i32 @hpl_ui_poll_key()");
            let _ = writeln!(
                output,
                "declare i32 @hpl_ui_text_input(i32, i32, i32, i32, i32, i32, i32, i32, i32, i32, i32, ptr, i32, i32, ptr, i32, i32)"
            );
            let _ = writeln!(output, "declare ptr @hpl_ui_input_get(i32)");
            let _ = writeln!(output, "declare void @hpl_ui_input_set(i32, ptr)");
            let _ = writeln!(output, "declare i32 @hpl_ui_input_focused(i32)");
            let _ = writeln!(
                output,
                "declare void @hpl_ui_clip_push(i32, i32, i32, i32)"
            );
            let _ = writeln!(output, "declare void @hpl_ui_clip_pop()");
            let _ = writeln!(
                output,
                "declare i32 @hpl_ui_scroll_begin(i32, i32, i32, i32, i32, i32)"
            );
            let _ = writeln!(
                output,
                "declare void @hpl_ui_scroll_end(i32, i32, i32, i32, i32, i32)"
            );
            let _ = writeln!(output, "declare i32 @hpl_ui_scroll_get(i32)");
            let _ = writeln!(output, "declare void @hpl_ui_scroll_set(i32, i32)");
        }
        for declaration in &self.intrinsics {
            let _ = writeln!(output, "{declaration}");
        }
        let _ = writeln!(output);
        let _ = writeln!(output, "define void @hpl_trap() {{");
        let _ = writeln!(output, "entry:");
        let _ = writeln!(output, "  call void @exit(i32 1)");
        let _ = writeln!(output, "  unreachable");
        let _ = writeln!(output, "}}\n");
        self.emit_struct_type_definitions(&mut output);
        for (index, text) in self.strings.iter().enumerate() {
            let (len, encoded) = format_llvm_string_bytes(text);
            let _ = writeln!(
                output,
                "@str.{index} = private unnamed_addr constant [{len} x i8] c\"{encoded}\", align 1"
            );
        }
        for (index, binding) in self.program.bindings.iter().enumerate() {
            if binding.owner != BindingOwner::Global {
                continue;
            }
            if binding.value_type == PrimitiveType::Void {
                continue;
            }
            let llvm_type = read_llvm_type(binding.value_type, binding.span)?;
            let zero = read_zero_literal(binding.value_type, binding.span)?;
            let _ = writeln!(
                output,
                "@hpl_global_{index} = internal global {llvm_type} {zero}"
            );
        }
        let _ = writeln!(output);
        output.push_str(&self.body);
        Ok(output)
    }

    // ====== emit_struct_type_definitions ====== //
    fn emit_struct_type_definitions(&self, output: &mut String) {
        for (index, definition) in self.program.structs.iter().enumerate() {
            let mut field_types = Vec::with_capacity(definition.fields.len());
            let mut supported = true;
            for field in &definition.fields {
                match read_llvm_type(field.value_type, definition.span) {
                    Ok(llvm_type) => field_types.push(llvm_type),
                    Err(_) => {
                        supported = false;
                        break;
                    }
                }
            }
            if supported {
                let _ = writeln!(
                    output,
                    "%hpl.struct.{index} = type {{ {} }}",
                    field_types.join(", ")
                );
            }
        }
    }
}
