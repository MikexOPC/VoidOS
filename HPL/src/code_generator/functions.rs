use super::composites::{ScopeDrops, collect_borrowed_temps, compute_scope_drops, type_needs_drop};
use super::emitter::LlvmEmitter;
use super::types::read_llvm_type;
use crate::diagnostics::Diagnostic;
use crate::intermediate_representation::control_flow::{
    ControlFlowGraph, Step, StepKind, TerminatorKind,
};
use crate::intermediate_representation::{AccessMode, BindingOwner, Constant, PrimitiveType};
use std::fmt::Write;

impl LlvmEmitter<'_> {
    // ====== emit_global_initializer ====== //
    pub fn emit_global_initializer(&mut self) -> Result<(), Diagnostic> {
        self.next_register = 0;
        self.next_label = 0;
        self.borrowed_temps = collect_borrowed_temps(&self.flow.global_initialization);
        let _ = writeln!(self.body, "define void @hpl_init_globals() {{");
        let _ = writeln!(self.body, "entry:");
        self.emit_graph_allocas(None, &self.flow.global_initialization)?;
        let _ = writeln!(self.body, "  br label %bb0");
        self.emit_graph_blocks(None, &self.flow.global_initialization, PrimitiveType::Void)?;
        let _ = writeln!(self.body, "}}\n");
        Ok(())
    }

    // ====== emit_user_function ====== //
    pub fn emit_user_function(&mut self, function_index: usize) -> Result<(), Diagnostic> {
        self.next_register = 0;
        self.next_label = 0;
        let graph = &self.flow.functions[function_index];
        self.borrowed_temps = collect_borrowed_temps(graph);
        let function = &self.program.functions[function_index];
        let return_llvm = read_llvm_type(function.result_type, function.span)?;
        let mut params = String::new();
        for (pos, &binding_id) in function.parameters.iter().enumerate() {
            if pos > 0 {
                params.push_str(", ");
            }
            let binding = &self.program.bindings[binding_id];
            let param_type = if binding.access == AccessMode::Owned {
                read_llvm_type(binding.value_type, binding.span)?
            } else {
                "ptr".to_owned()
            };
            let _ = write!(params, "{param_type} %arg_{binding_id}");
        }
        let _ = writeln!(
            self.body,
            "define {return_llvm} @hpl_fn_{function_index}({params}) {{"
        );
        let _ = writeln!(self.body, "entry:");
        self.emit_graph_allocas(Some(function_index), graph)?;
        for &binding_id in &function.parameters {
            let binding = &self.program.bindings[binding_id];
            let param_type = if binding.access == AccessMode::Owned {
                read_llvm_type(binding.value_type, binding.span)?
            } else {
                "ptr".to_owned()
            };
            let _ = writeln!(
                self.body,
                "  store {param_type} %arg_{binding_id}, ptr %b{binding_id}"
            );
        }
        let _ = writeln!(self.body, "  br label %bb0");
        self.emit_graph_blocks(Some(function_index), graph, function.result_type)?;
        let _ = writeln!(self.body, "}}\n");
        Ok(())
    }

    // ====== emit_graph_allocas ====== //
    fn emit_graph_allocas(
        &mut self,
        owner: Option<usize>,
        graph: &ControlFlowGraph,
    ) -> Result<(), Diagnostic> {
        if let Some(function_index) = owner {
            for (binding_id, binding) in self.program.bindings.iter().enumerate() {
                let belongs = matches!(
                    binding.owner,
                    BindingOwner::Local(id) | BindingOwner::Parameter(id) if id == function_index
                );
                if belongs && binding.value_type != PrimitiveType::Void {
                    let llvm_type = if binding.access == AccessMode::Owned {
                        read_llvm_type(binding.value_type, binding.span)?
                    } else {
                        "ptr".to_owned()
                    };
                    let _ = writeln!(self.body, "  %b{binding_id} = alloca {llvm_type}");
                    if binding.access == AccessMode::Owned
                        && type_needs_drop(self.program, binding.value_type)
                    {
                        let _ = writeln!(
                            self.body,
                            "  store {llvm_type} zeroinitializer, ptr %b{binding_id}"
                        );
                    }
                }
            }
        }
        for (temp_id, &temp_type) in graph.temporaries.iter().enumerate() {
            if temp_type != PrimitiveType::Void {
                let llvm_type = if self.borrowed_temps[temp_id] {
                    "ptr".to_owned()
                } else {
                    read_llvm_type(temp_type, self.program.functions[0].span)?
                };
                let _ = writeln!(self.body, "  %t{temp_id} = alloca {llvm_type}");
            }
        }
        Ok(())
    }

    // ====== emit_graph_blocks ====== //
    fn emit_graph_blocks(
        &mut self,
        owner: Option<usize>,
        graph: &ControlFlowGraph,
        result_type: PrimitiveType,
    ) -> Result<(), Diagnostic> {
        let scopes = compute_scope_drops(graph, self.program);
        for (block_id, block) in graph.blocks.iter().enumerate() {
            let _ = writeln!(self.body, "bb{block_id}:");
            let mut depth = scopes.entry_depths[block_id];
            for step in &block.steps {
                self.emit_step(graph, step, &scopes, &mut depth)?;
            }
            self.emit_terminator(
                owner,
                graph,
                &block.terminator.kind,
                result_type,
                block.terminator.span,
            )?;
        }
        Ok(())
    }

    // ====== emit_step ====== //
    fn emit_step(
        &mut self,
        graph: &ControlFlowGraph,
        step: &Step,
        scopes: &ScopeDrops,
        depth: &mut usize,
    ) -> Result<(), Diagnostic> {
        let span = step.span;
        match &step.kind {
            StepKind::EnterScope => {
                *depth += 1;
                Ok(())
            }
            StepKind::LeaveScope => {
                if let Some(bindings) = scopes.bindings_at_depth.get(*depth) {
                    for &(binding_id, value_type) in bindings {
                        let slot = format!("%b{binding_id}");
                        self.emit_drop_value(&slot, value_type);
                    }
                }
                *depth = depth.saturating_sub(1);
                Ok(())
            }
            StepKind::Discard { source } => {
                let value_type = graph.temporaries[*source];
                if !self.borrowed_temps[*source] && type_needs_drop(self.program, value_type) {
                    let slot = format!("%t{source}");
                    self.emit_drop_value(&slot, value_type);
                }
                Ok(())
            }
            StepKind::LoadConstant { target, value } => {
                self.emit_load_constant(graph, *target, value, span)
            }
            StepKind::LoadBinding { target, binding } => {
                let value_type = graph.temporaries[*target];
                let llvm_type = read_llvm_type(value_type, span)?;
                let ptr = self.binding_pointer(*binding);
                let val = self.next_value();
                let _ = writeln!(self.body, "  {val} = load {llvm_type}, ptr {ptr}");
                let _ = writeln!(self.body, "  store {llvm_type} {val}, ptr %t{target}");
                if type_needs_drop(self.program, value_type) {
                    let slot = format!("%t{target}");
                    self.emit_retain_value(&slot, value_type);
                }
                Ok(())
            }
            StepKind::MoveBinding { target, binding } => {
                let value_type = graph.temporaries[*target];
                let llvm_type = read_llvm_type(value_type, span)?;
                let ptr = self.binding_pointer(*binding);
                let val = self.next_value();
                let _ = writeln!(self.body, "  {val} = load {llvm_type}, ptr {ptr}");
                let _ = writeln!(self.body, "  store {llvm_type} {val}, ptr %t{target}");
                let _ = writeln!(self.body, "  store {llvm_type} zeroinitializer, ptr {ptr}");
                Ok(())
            }
            StepKind::ReadIntoBinding { binding, .. } => self.emit_read_into(*binding, span),
            StepKind::DeclareBinding { binding, source }
            | StepKind::StoreBinding { binding, source } => {
                let value_type = self.program.bindings[*binding].value_type;
                let llvm_type = read_llvm_type(value_type, span)?;
                let val = self.load_temp(graph, *source, span)?;
                let ptr = self.binding_pointer(*binding);
                if self.program.bindings[*binding].access == AccessMode::Owned
                    && type_needs_drop(self.program, value_type)
                {
                    self.emit_drop_value(&ptr, value_type);
                }
                let _ = writeln!(self.body, "  store {llvm_type} {val}, ptr {ptr}");
                Ok(())
            }
            StepKind::Copy { target, source } => {
                let value_type = graph.temporaries[*target];
                if value_type == PrimitiveType::Void {
                    return Ok(());
                }
                if self.borrowed_temps[*target] {
                    let ptr = self.next_value();
                    let _ = writeln!(self.body, "  {ptr} = load ptr, ptr %t{source}");
                    let _ = writeln!(self.body, "  store ptr {ptr}, ptr %t{target}");
                    return Ok(());
                }
                let llvm_type = read_llvm_type(value_type, span)?;
                let val = self.load_temp(graph, *source, span)?;
                let _ = writeln!(self.body, "  store {llvm_type} {val}, ptr %t{target}");
                Ok(())
            }
            StepKind::BorrowBinding {
                target, binding, ..
            } => {
                self.emit_borrow_binding(*target, *binding);
                Ok(())
            }
            StepKind::BorrowField {
                target,
                binding,
                path,
                ..
            } => self.emit_borrow_field(*target, *binding, path, span),
            StepKind::LoadField {
                target,
                binding,
                path,
            } => self.emit_load_field(*target, *binding, path, span),
            StepKind::StoreField {
                binding,
                path,
                source,
            } => self.emit_store_field(graph, *binding, path, *source, span),
            StepKind::Construct {
                target,
                struct_id,
                fields,
            } => self.emit_construct_struct(graph, *target, *struct_id, fields, span),
            StepKind::ConstructArray { target, elements } => {
                self.emit_construct_array(graph, *target, elements, span)
            }
            StepKind::RepeatArray {
                target,
                value,
                count,
            } => self.emit_repeat_array(graph, *target, *value, *count, span),
            StepKind::LoadIndex {
                target,
                array,
                index,
            } => self.emit_load_index(graph, *target, *array, *index, span),
            StepKind::LoadFieldOf {
                target,
                object,
                field,
            } => self.emit_load_field_of(graph, *target, *object, *field, span),
            StepKind::StorePath {
                binding,
                path,
                source,
            } => self.emit_store_path(graph, *binding, path, *source, span),
            StepKind::CheckedNegate { target, operand } => {
                self.emit_checked_negate(graph, *target, *operand, span)
            }
            StepKind::LogicalNot { target, operand } => {
                self.emit_logical_not(graph, *target, *operand, span)
            }
            StepKind::BitwiseNot { target, operand } => {
                self.emit_bitwise_not(graph, *target, *operand, span)
            }
            StepKind::IncrementBinding { binding } => self.emit_checked_increment(*binding, span),
            StepKind::Binary {
                target,
                operator,
                left,
                right,
            } => self.emit_binary(graph, *target, *operator, (*left, *right), span),
            StepKind::Call {
                target,
                callee,
                arguments,
                origin,
            } => self.emit_call(graph, (*target, *callee, arguments, *origin), span),
        }
    }

    // ====== emit_load_constant ====== //
    fn emit_load_constant(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        value: &Constant,
        span: crate::diagnostics::Span,
    ) -> Result<(), Diagnostic> {
        let llvm_type = read_llvm_type(graph.temporaries[target], span)?;
        match value {
            Constant::Boolean(flag) => {
                let lit = if *flag { "true" } else { "false" };
                let _ = writeln!(self.body, "  store i1 {lit}, ptr %t{target}");
            }
            Constant::Integer(number) => {
                let _ = writeln!(self.body, "  store {llvm_type} {number}, ptr %t{target}");
            }
            Constant::Float(bits) => {
                let encoded_bits = match graph.temporaries[target] {
                    PrimitiveType::Float(crate::integer_kind::FloatKind::F32) => {
                        (f64::from_bits(*bits) as f32 as f64).to_bits()
                    }
                    _ => *bits,
                };
                let _ = writeln!(
                    self.body,
                    "  store {llvm_type} 0x{encoded_bits:016X}, ptr %t{target}"
                );
            }
            Constant::Char(character) => {
                let code = u32::from(*character);
                let _ = writeln!(self.body, "  store i32 {code}, ptr %t{target}");
            }
            Constant::String(text) => {
                let id = self.intern_string(text);
                let _ = writeln!(
                    self.body,
                    "  store %hpl.string {{ ptr @str.{id}, ptr null }}, ptr %t{target}"
                );
            }
        }
        Ok(())
    }

    // ====== emit_terminator ====== //
    fn emit_terminator(
        &mut self,
        owner: Option<usize>,
        graph: &ControlFlowGraph,
        kind: &TerminatorKind,
        result_type: PrimitiveType,
        span: crate::diagnostics::Span,
    ) -> Result<(), Diagnostic> {
        match kind {
            TerminatorKind::Jump(target) => {
                let _ = writeln!(self.body, "  br label %bb{target}");
            }
            TerminatorKind::Branch {
                condition,
                if_true,
                if_false,
            } => {
                let cond = self.load_temp(graph, *condition, span)?;
                let _ = writeln!(
                    self.body,
                    "  br i1 {cond}, label %bb{if_true}, label %bb{if_false}"
                );
            }
            TerminatorKind::Return(None) => {
                self.emit_function_drops(owner);
                let _ = writeln!(self.body, "  ret void");
            }
            TerminatorKind::Return(Some(operand)) => {
                let llvm_type = read_llvm_type(result_type, span)?;
                let val = self.load_temp(graph, *operand, span)?;
                self.emit_function_drops(owner);
                let _ = writeln!(self.body, "  ret {llvm_type} {val}");
            }
            TerminatorKind::Unreachable => {
                let _ = writeln!(self.body, "  unreachable");
            }
        }
        Ok(())
    }

    // ====== binding_pointer ====== //
    pub fn binding_pointer(&self, binding: usize) -> String {
        if self.program.bindings[binding].owner == BindingOwner::Global {
            format!("@hpl_global_{binding}")
        } else {
            format!("%b{binding}")
        }
    }

    // ====== load_temp ====== //
    pub fn load_temp(
        &mut self,
        graph: &ControlFlowGraph,
        temporary: usize,
        span: crate::diagnostics::Span,
    ) -> Result<String, Diagnostic> {
        let llvm_type = read_llvm_type(graph.temporaries[temporary], span)?;
        let value = self.next_value();
        let _ = writeln!(self.body, "  {value} = load {llvm_type}, ptr %t{temporary}");
        Ok(value)
    }
}
