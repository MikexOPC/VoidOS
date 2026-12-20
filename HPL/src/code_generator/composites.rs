use super::emitter::LlvmEmitter;
use super::types::{create_error, read_llvm_type};
use crate::diagnostics::{CodegenError, Diagnostic, Span};
use crate::intermediate_representation::control_flow::{
    ControlFlowGraph, ENTRY_BLOCK, FlowPathStep, StepKind, TerminatorKind,
};
use crate::intermediate_representation::{AccessMode, IntermediateProgram, PrimitiveType};
use std::collections::BTreeSet;
use std::fmt::Write;

pub(super) struct ScopeDrops {
    pub entry_depths: Vec<usize>,
    pub bindings_at_depth: Vec<Vec<(usize, PrimitiveType)>>,
}

// ====== compute_scope_drops ====== //
pub(super) fn compute_scope_drops(
    graph: &ControlFlowGraph,
    program: &IntermediateProgram,
) -> ScopeDrops {
    let mut entry_depths: Vec<Option<usize>> = vec![None; graph.blocks.len()];
    if !graph.blocks.is_empty() {
        entry_depths[ENTRY_BLOCK] = Some(0);
        let mut queue = vec![ENTRY_BLOCK];
        while let Some(block_id) = queue.pop() {
            let mut depth = entry_depths[block_id].unwrap_or(0);
            for step in &graph.blocks[block_id].steps {
                match step.kind {
                    StepKind::EnterScope => depth += 1,
                    StepKind::LeaveScope => depth = depth.saturating_sub(1),
                    _ => {}
                }
            }
            let successors: Vec<usize> = match graph.blocks[block_id].terminator.kind {
                TerminatorKind::Jump(target) => vec![target],
                TerminatorKind::Branch {
                    if_true, if_false, ..
                } => vec![if_true, if_false],
                _ => Vec::new(),
            };
            for succ in successors {
                if entry_depths[succ].is_none() {
                    entry_depths[succ] = Some(depth);
                    queue.push(succ);
                }
            }
        }
    }
    let mut max_depth = 0usize;
    let mut per_depth: Vec<BTreeSet<usize>> = Vec::new();
    for (block_id, block) in graph.blocks.iter().enumerate() {
        let Some(mut depth) = entry_depths[block_id] else {
            continue;
        };
        for step in &block.steps {
            match step.kind {
                StepKind::EnterScope => {
                    depth += 1;
                    max_depth = max_depth.max(depth);
                }
                StepKind::LeaveScope => depth = depth.saturating_sub(1),
                StepKind::DeclareBinding { binding, .. } if depth > 0 => {
                    if per_depth.len() <= depth {
                        per_depth.resize_with(depth + 1, BTreeSet::new);
                    }
                    per_depth[depth].insert(binding);
                }
                _ => {}
            }
        }
    }
    if per_depth.len() <= max_depth {
        per_depth.resize_with(max_depth + 1, BTreeSet::new);
    }
    let bindings_at_depth = per_depth
        .into_iter()
        .map(|set| {
            set.into_iter()
                .filter_map(|id| {
                    let meta = &program.bindings[id];
                    (meta.access == AccessMode::Owned && type_needs_drop(program, meta.value_type))
                        .then_some((id, meta.value_type))
                })
                .collect()
        })
        .collect();
    ScopeDrops {
        entry_depths: entry_depths
            .into_iter()
            .map(|value| value.unwrap_or(0))
            .collect(),
        bindings_at_depth,
    }
}

// ====== type_needs_drop ====== //
pub(super) fn type_needs_drop(program: &IntermediateProgram, value_type: PrimitiveType) -> bool {
    match value_type {
        PrimitiveType::Buffer | PrimitiveType::List(_) | PrimitiveType::String => true,
        PrimitiveType::Struct(struct_id) => program.structs[struct_id]
            .fields
            .iter()
            .any(|field| type_needs_drop(program, field.value_type)),
        PrimitiveType::Array { element, .. } => {
            type_needs_drop(program, element.to_primitive_type())
        }
        _ => false,
    }
}

// ====== collect_borrowed_temps ====== //
pub(super) fn collect_borrowed_temps(graph: &ControlFlowGraph) -> Vec<bool> {
    let mut borrowed = vec![false; graph.temporaries.len()];
    let mut changed = true;
    while changed {
        changed = false;
        for block in &graph.blocks {
            for step in &block.steps {
                match &step.kind {
                    StepKind::BorrowBinding { target, .. }
                    | StepKind::BorrowField { target, .. } => {
                        if !borrowed[*target] {
                            borrowed[*target] = true;
                            changed = true;
                        }
                    }
                    StepKind::Copy { target, source }
                        if borrowed[*source] && !borrowed[*target] =>
                    {
                        borrowed[*target] = true;
                        changed = true;
                    }
                    _ => {}
                }
            }
        }
    }
    borrowed
}

impl LlvmEmitter<'_> {
    // ====== read_binding_address ====== //
    pub fn read_binding_address(&mut self, binding: usize) -> String {
        let slot = self.binding_pointer(binding);
        if self.program.bindings[binding].access == AccessMode::Owned {
            return slot;
        }
        let ptr = self.next_value();
        let _ = writeln!(self.body, "  {ptr} = load ptr, ptr {slot}");
        ptr
    }

    // ====== emit_borrow_binding ====== //
    pub fn emit_borrow_binding(&mut self, target: usize, binding: usize) {
        let addr = self.read_binding_address(binding);
        let _ = writeln!(self.body, "  store ptr {addr}, ptr %t{target}");
    }

    // ====== emit_borrow_field ====== //
    pub fn emit_borrow_field(
        &mut self,
        target: usize,
        binding: usize,
        path: &[usize],
        span: Span,
    ) -> Result<(), Diagnostic> {
        let (ptr, _) = self.emit_field_gep(binding, path, span)?;
        let _ = writeln!(self.body, "  store ptr {ptr}, ptr %t{target}");
        Ok(())
    }

    // ====== emit_load_field ====== //
    pub fn emit_load_field(
        &mut self,
        target: usize,
        binding: usize,
        path: &[usize],
        span: Span,
    ) -> Result<(), Diagnostic> {
        let (ptr, field_type) = self.emit_field_gep(binding, path, span)?;
        let llvm_type = read_llvm_type(field_type, span)?;
        let val = self.next_value();
        let _ = writeln!(self.body, "  {val} = load {llvm_type}, ptr {ptr}");
        let _ = writeln!(self.body, "  store {llvm_type} {val}, ptr %t{target}");
        if type_needs_drop(self.program, field_type) {
            let slot = format!("%t{target}");
            self.emit_retain_value(&slot, field_type);
        }
        Ok(())
    }

    // ====== emit_store_field ====== //
    pub fn emit_store_field(
        &mut self,
        graph: &ControlFlowGraph,
        binding: usize,
        path: &[usize],
        source: usize,
        span: Span,
    ) -> Result<(), Diagnostic> {
        let (ptr, field_type) = self.emit_field_gep(binding, path, span)?;
        let llvm_type = read_llvm_type(field_type, span)?;
        let val = self.load_temp(graph, source, span)?;
        if type_needs_drop(self.program, field_type) {
            self.emit_drop_value(&ptr, field_type);
        }
        let _ = writeln!(self.body, "  store {llvm_type} {val}, ptr {ptr}");
        Ok(())
    }

    // ====== emit_field_gep ====== //
    fn emit_field_gep(
        &mut self,
        binding: usize,
        path: &[usize],
        span: Span,
    ) -> Result<(String, PrimitiveType), Diagnostic> {
        let mut current_ptr = self.read_binding_address(binding);
        let mut current_type = self.program.bindings[binding].value_type;
        for &field_index in path {
            let PrimitiveType::Struct(struct_id) = current_type else {
                return Err(create_error(CodegenError::Unsupported, span));
            };
            let next_ptr = self.next_value();
            let _ = writeln!(
                self.body,
                "  {next_ptr} = getelementptr inbounds %hpl.struct.{struct_id}, ptr {current_ptr}, i32 0, i32 {field_index}"
            );
            current_ptr = next_ptr;
            current_type = self.program.structs[struct_id].fields[field_index].value_type;
        }
        Ok((current_ptr, current_type))
    }

    // ====== emit_construct_struct ====== //
    pub fn emit_construct_struct(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        struct_id: usize,
        fields: &[usize],
        span: Span,
    ) -> Result<(), Diagnostic> {
        for (field_index, &field_temp) in fields.iter().enumerate() {
            let field_type = self.program.structs[struct_id].fields[field_index].value_type;
            let llvm_type = read_llvm_type(field_type, span)?;
            let val = self.load_temp(graph, field_temp, span)?;
            let ptr = self.next_value();
            let _ = writeln!(
                self.body,
                "  {ptr} = getelementptr inbounds %hpl.struct.{struct_id}, ptr %t{target}, i32 0, i32 {field_index}"
            );
            let _ = writeln!(self.body, "  store {llvm_type} {val}, ptr {ptr}");
        }
        Ok(())
    }

    // ====== emit_construct_array ====== //
    pub fn emit_construct_array(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        elements: &[usize],
        span: Span,
    ) -> Result<(), Diagnostic> {
        let PrimitiveType::Array { element, length } = graph.temporaries[target] else {
            return Err(create_error(CodegenError::Unsupported, span));
        };
        let elem_llvm = read_llvm_type(element.to_primitive_type(), span)?;
        let arr_llvm = format!("[{length} x {elem_llvm}]");
        for (index, &elem_temp) in elements.iter().enumerate() {
            let val = self.load_temp(graph, elem_temp, span)?;
            let ptr = self.next_value();
            let _ = writeln!(
                self.body,
                "  {ptr} = getelementptr inbounds {arr_llvm}, ptr %t{target}, i64 0, i64 {index}"
            );
            let _ = writeln!(self.body, "  store {elem_llvm} {val}, ptr {ptr}");
        }
        Ok(())
    }

    // ====== emit_repeat_array ====== //
    pub fn emit_repeat_array(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        value_temp: usize,
        count: usize,
        span: Span,
    ) -> Result<(), Diagnostic> {
        let PrimitiveType::Array { element, length } = graph.temporaries[target] else {
            return Err(create_error(CodegenError::Unsupported, span));
        };
        let elem_llvm = read_llvm_type(element.to_primitive_type(), span)?;
        let arr_llvm = format!("[{length} x {elem_llvm}]");
        let seed = self.load_temp(graph, value_temp, span)?;
        let idx_slot = self.next_value();
        let loop_head = self.next_block("rep_head");
        let loop_body = self.next_block("rep_body");
        let loop_done = self.next_block("rep_done");
        let _ = writeln!(self.body, "  {idx_slot} = alloca i64");
        let _ = writeln!(self.body, "  store i64 0, ptr {idx_slot}");
        let _ = writeln!(self.body, "  br label %{loop_head}");
        let _ = writeln!(self.body, "{loop_head}:");
        let idx = self.next_value();
        let cond = self.next_value();
        let _ = writeln!(self.body, "  {idx} = load i64, ptr {idx_slot}");
        let _ = writeln!(self.body, "  {cond} = icmp ult i64 {idx}, {count}");
        let _ = writeln!(
            self.body,
            "  br i1 {cond}, label %{loop_body}, label %{loop_done}"
        );
        let _ = writeln!(self.body, "{loop_body}:");
        let elem_ptr = self.next_value();
        let next_idx = self.next_value();
        let _ = writeln!(
            self.body,
            "  {elem_ptr} = getelementptr inbounds {arr_llvm}, ptr %t{target}, i64 0, i64 {idx}"
        );
        let _ = writeln!(self.body, "  store {elem_llvm} {seed}, ptr {elem_ptr}");
        let elem_type = element.to_primitive_type();
        if type_needs_drop(self.program, elem_type) {
            self.emit_retain_value(&elem_ptr, elem_type);
        }
        let _ = writeln!(self.body, "  {next_idx} = add i64 {idx}, 1");
        let _ = writeln!(self.body, "  store i64 {next_idx}, ptr {idx_slot}");
        let _ = writeln!(self.body, "  br label %{loop_head}");
        let _ = writeln!(self.body, "{loop_done}:");
        if type_needs_drop(self.program, elem_type) {
            let seed_slot = format!("%t{value_temp}");
            self.emit_drop_value(&seed_slot, elem_type);
        }
        Ok(())
    }

    // ====== emit_load_index ====== //
    pub fn emit_load_index(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        array_temp: usize,
        index_temp: usize,
        span: Span,
    ) -> Result<(), Diagnostic> {
        let arr_ptr = self.read_temp_address(array_temp);
        let idx32 = self.load_temp(graph, index_temp, span)?;
        let (elem_type, elem_llvm, elem_ptr) = match graph.temporaries[array_temp] {
            PrimitiveType::Array { element, length } => {
                let elem_type = element.to_primitive_type();
                let elem_llvm = read_llvm_type(elem_type, span)?;
                let arr_llvm = format!("[{length} x {elem_llvm}]");
                let idx64 = self.emit_bounds_check(&idx32, length);
                let elem_ptr = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {elem_ptr} = getelementptr inbounds {arr_llvm}, ptr {arr_ptr}, i64 0, i64 {idx64}"
                );
                (elem_type, elem_llvm, elem_ptr)
            }
            PrimitiveType::List(element) => {
                let elem_type = element.to_primitive_type();
                let elem_llvm = read_llvm_type(elem_type, span)?;
                let elem_size = self.emit_sizeof_type(&elem_llvm);
                let elem_ptr = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {elem_ptr} = call ptr @hpl_list_elem_ptr(ptr {arr_ptr}, i32 {idx32}, i64 {elem_size})"
                );
                (elem_type, elem_llvm, elem_ptr)
            }
            _ => return Err(create_error(CodegenError::Unsupported, span)),
        };
        let val = self.next_value();
        let _ = writeln!(self.body, "  {val} = load {elem_llvm}, ptr {elem_ptr}");
        let _ = writeln!(self.body, "  store {elem_llvm} {val}, ptr %t{target}");
        if type_needs_drop(self.program, elem_type) {
            let slot = format!("%t{target}");
            self.emit_retain_value(&slot, elem_type);
        }
        if !self.borrowed_temps[array_temp]
            && type_needs_drop(self.program, graph.temporaries[array_temp])
        {
            let arr_slot = format!("%t{array_temp}");
            self.emit_drop_value(&arr_slot, graph.temporaries[array_temp]);
        }
        Ok(())
    }

    // ====== emit_load_field_of ====== //
    pub fn emit_load_field_of(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        object_temp: usize,
        field_index: usize,
        span: Span,
    ) -> Result<(), Diagnostic> {
        let PrimitiveType::Struct(struct_id) = graph.temporaries[object_temp] else {
            return Err(create_error(CodegenError::Unsupported, span));
        };
        let field_type = self.program.structs[struct_id].fields[field_index].value_type;
        let llvm_type = read_llvm_type(field_type, span)?;
        let obj_ptr = self.read_temp_address(object_temp);
        let field_ptr = self.next_value();
        let val = self.next_value();
        let _ = writeln!(
            self.body,
            "  {field_ptr} = getelementptr inbounds %hpl.struct.{struct_id}, ptr {obj_ptr}, i32 0, i32 {field_index}"
        );
        let _ = writeln!(self.body, "  {val} = load {llvm_type}, ptr {field_ptr}");
        let _ = writeln!(self.body, "  store {llvm_type} {val}, ptr %t{target}");
        if type_needs_drop(self.program, field_type) {
            let slot = format!("%t{target}");
            self.emit_retain_value(&slot, field_type);
        }
        if !self.borrowed_temps[object_temp]
            && type_needs_drop(self.program, graph.temporaries[object_temp])
        {
            let obj_slot = format!("%t{object_temp}");
            self.emit_drop_value(&obj_slot, graph.temporaries[object_temp]);
        }
        Ok(())
    }

    // ====== emit_store_path ====== //
    pub fn emit_store_path(
        &mut self,
        graph: &ControlFlowGraph,
        binding: usize,
        path: &[FlowPathStep],
        source: usize,
        span: Span,
    ) -> Result<(), Diagnostic> {
        let mut current_ptr = self.read_binding_address(binding);
        let mut current_type = self.program.bindings[binding].value_type;
        for step in path {
            match step {
                FlowPathStep::Field(field_index) => {
                    let PrimitiveType::Struct(struct_id) = current_type else {
                        return Err(create_error(CodegenError::Unsupported, span));
                    };
                    let next_ptr = self.next_value();
                    let _ = writeln!(
                        self.body,
                        "  {next_ptr} = getelementptr inbounds %hpl.struct.{struct_id}, ptr {current_ptr}, i32 0, i32 {field_index}"
                    );
                    current_ptr = next_ptr;
                    current_type = self.program.structs[struct_id].fields[*field_index].value_type;
                }
                FlowPathStep::Index(index_temp) => {
                    let idx32 = self.load_temp(graph, *index_temp, span)?;
                    match current_type {
                        PrimitiveType::Array { element, length } => {
                            let elem_type = element.to_primitive_type();
                            let elem_llvm = read_llvm_type(elem_type, span)?;
                            let arr_llvm = format!("[{length} x {elem_llvm}]");
                            let idx64 = self.emit_bounds_check(&idx32, length);
                            let next_ptr = self.next_value();
                            let _ = writeln!(
                                self.body,
                                "  {next_ptr} = getelementptr inbounds {arr_llvm}, ptr {current_ptr}, i64 0, i64 {idx64}"
                            );
                            current_ptr = next_ptr;
                            current_type = elem_type;
                        }
                        PrimitiveType::List(element) => {
                            let elem_type = element.to_primitive_type();
                            let elem_llvm = read_llvm_type(elem_type, span)?;
                            let elem_size = self.emit_sizeof_type(&elem_llvm);
                            let next_ptr = self.next_value();
                            let _ = writeln!(
                                self.body,
                                "  {next_ptr} = call ptr @hpl_list_elem_ptr(ptr {current_ptr}, i32 {idx32}, i64 {elem_size})"
                            );
                            current_ptr = next_ptr;
                            current_type = elem_type;
                        }
                        _ => return Err(create_error(CodegenError::Unsupported, span)),
                    }
                }
            }
        }
        let llvm_type = read_llvm_type(current_type, span)?;
        let val = self.load_temp(graph, source, span)?;
        if type_needs_drop(self.program, current_type) {
            self.emit_drop_value(&current_ptr, current_type);
        }
        let _ = writeln!(self.body, "  store {llvm_type} {val}, ptr {current_ptr}");
        Ok(())
    }

    // ====== read_temp_address ====== //
    fn read_temp_address(&mut self, temp_id: usize) -> String {
        if self.borrowed_temps[temp_id] {
            let ptr = self.next_value();
            let _ = writeln!(self.body, "  {ptr} = load ptr, ptr %t{temp_id}");
            return ptr;
        }
        format!("%t{temp_id}")
    }

    // ====== emit_bounds_check ====== //
    fn emit_bounds_check(&mut self, idx32: &str, length: usize) -> String {
        let is_neg = self.next_value();
        let is_oob = self.next_value();
        let bad = self.next_value();
        let trap_label = self.next_block("idx_trap");
        let ok_label = self.next_block("idx_ok");
        let _ = writeln!(self.body, "  {is_neg} = icmp slt i32 {idx32}, 0");
        let _ = writeln!(self.body, "  {is_oob} = icmp sge i32 {idx32}, {length}");
        let _ = writeln!(self.body, "  {bad} = or i1 {is_neg}, {is_oob}");
        let _ = writeln!(
            self.body,
            "  br i1 {bad}, label %{trap_label}, label %{ok_label}"
        );
        let _ = writeln!(self.body, "{trap_label}:");
        let _ = writeln!(self.body, "  call void @hpl_trap()");
        let _ = writeln!(self.body, "  unreachable");
        let _ = writeln!(self.body, "{ok_label}:");
        let idx64 = self.next_value();
        let _ = writeln!(self.body, "  {idx64} = sext i32 {idx32} to i64");
        idx64
    }

    // ====== emit_retain_value ====== //
    pub fn emit_retain_value(&mut self, ptr: &str, value_type: PrimitiveType) {
        match value_type {
            PrimitiveType::String => {
                let _ = writeln!(self.body, "  call void @hpl_string_retain(ptr {ptr})");
            }
            PrimitiveType::Struct(struct_id) => {
                let fields: Vec<(usize, PrimitiveType)> = self.program.structs[struct_id]
                    .fields
                    .iter()
                    .enumerate()
                    .filter(|(_, field)| type_needs_drop(self.program, field.value_type))
                    .map(|(index, field)| (index, field.value_type))
                    .collect();
                for (field_index, field_type) in fields {
                    let field_ptr = self.next_value();
                    let _ = writeln!(
                        self.body,
                        "  {field_ptr} = getelementptr inbounds %hpl.struct.{struct_id}, ptr {ptr}, i32 0, i32 {field_index}"
                    );
                    self.emit_retain_value(&field_ptr, field_type);
                }
            }
            PrimitiveType::Array { element, length } => {
                let elem_type = element.to_primitive_type();
                if !type_needs_drop(self.program, elem_type) {
                    return;
                }
                self.emit_array_element_hook(ptr, elem_type, length, true);
            }
            _ => {}
        }
    }

    // ====== emit_drop_value ====== //
    pub fn emit_drop_value(&mut self, ptr: &str, value_type: PrimitiveType) {
        match value_type {
            PrimitiveType::Buffer => {
                let _ = writeln!(self.body, "  call void @hpl_buffer_free(ptr {ptr})");
            }
            PrimitiveType::List(element) => {
                let elem_type = element.to_primitive_type();
                let Ok(elem_llvm) = read_llvm_type(elem_type, self.program.functions[0].span)
                else {
                    return;
                };
                let elem_size = self.emit_sizeof_type(&elem_llvm);
                if type_needs_drop(self.program, elem_type) {
                    let len = self.next_value();
                    let _ = writeln!(self.body, "  {len} = call i32 @hpl_list_len(ptr {ptr})");
                    let idx_slot = self.next_value();
                    let head = self.next_block("list_drop_head");
                    let body = self.next_block("list_drop_body");
                    let done = self.next_block("list_drop_done");
                    let _ = writeln!(self.body, "  {idx_slot} = alloca i32");
                    let _ = writeln!(self.body, "  store i32 0, ptr {idx_slot}");
                    let _ = writeln!(self.body, "  br label %{head}");
                    let _ = writeln!(self.body, "{head}:");
                    let idx = self.next_value();
                    let cond = self.next_value();
                    let _ = writeln!(self.body, "  {idx} = load i32, ptr {idx_slot}");
                    let _ = writeln!(self.body, "  {cond} = icmp slt i32 {idx}, {len}");
                    let _ = writeln!(self.body, "  br i1 {cond}, label %{body}, label %{done}");
                    let _ = writeln!(self.body, "{body}:");
                    let elem_ptr = self.next_value();
                    let _ = writeln!(
                        self.body,
                        "  {elem_ptr} = call ptr @hpl_list_elem_ptr(ptr {ptr}, i32 {idx}, i64 {elem_size})"
                    );
                    self.emit_drop_value(&elem_ptr, elem_type);
                    let next_idx = self.next_value();
                    let _ = writeln!(self.body, "  {next_idx} = add i32 {idx}, 1");
                    let _ = writeln!(self.body, "  store i32 {next_idx}, ptr {idx_slot}");
                    let _ = writeln!(self.body, "  br label %{head}");
                    let _ = writeln!(self.body, "{done}:");
                }
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_list_free(ptr {ptr}, i64 {elem_size})"
                );
            }
            PrimitiveType::String => {
                let _ = writeln!(self.body, "  call void @hpl_string_release(ptr {ptr})");
            }
            PrimitiveType::Struct(struct_id) => {
                let fields: Vec<(usize, PrimitiveType)> = self.program.structs[struct_id]
                    .fields
                    .iter()
                    .enumerate()
                    .filter(|(_, field)| type_needs_drop(self.program, field.value_type))
                    .map(|(index, field)| (index, field.value_type))
                    .collect();
                for (field_index, field_type) in fields {
                    let field_ptr = self.next_value();
                    let _ = writeln!(
                        self.body,
                        "  {field_ptr} = getelementptr inbounds %hpl.struct.{struct_id}, ptr {ptr}, i32 0, i32 {field_index}"
                    );
                    self.emit_drop_value(&field_ptr, field_type);
                }
            }
            PrimitiveType::Array { element, length } => {
                let elem_type = element.to_primitive_type();
                if !type_needs_drop(self.program, elem_type) {
                    return;
                }
                self.emit_array_element_hook(ptr, elem_type, length, false);
            }
            _ => {}
        }
    }

    // ====== emit_array_element_hook ====== //
    fn emit_array_element_hook(
        &mut self,
        ptr: &str,
        elem_type: PrimitiveType,
        length: usize,
        is_retain: bool,
    ) {
        let Ok(elem_llvm) = read_llvm_type(elem_type, self.program.functions[0].span) else {
            return;
        };
        let arr_llvm = format!("[{length} x {elem_llvm}]");
        let idx_slot = self.next_value();
        let head = self.next_block("arr_hook_head");
        let body = self.next_block("arr_hook_body");
        let done = self.next_block("arr_hook_done");
        let _ = writeln!(self.body, "  {idx_slot} = alloca i64");
        let _ = writeln!(self.body, "  store i64 0, ptr {idx_slot}");
        let _ = writeln!(self.body, "  br label %{head}");
        let _ = writeln!(self.body, "{head}:");
        let idx = self.next_value();
        let cond = self.next_value();
        let _ = writeln!(self.body, "  {idx} = load i64, ptr {idx_slot}");
        let _ = writeln!(self.body, "  {cond} = icmp ult i64 {idx}, {length}");
        let _ = writeln!(self.body, "  br i1 {cond}, label %{body}, label %{done}");
        let _ = writeln!(self.body, "{body}:");
        let elem_ptr = self.next_value();
        let _ = writeln!(
            self.body,
            "  {elem_ptr} = getelementptr inbounds {arr_llvm}, ptr {ptr}, i64 0, i64 {idx}"
        );
        if is_retain {
            self.emit_retain_value(&elem_ptr, elem_type);
        } else {
            self.emit_drop_value(&elem_ptr, elem_type);
        }
        let next_idx = self.next_value();
        let _ = writeln!(self.body, "  {next_idx} = add i64 {idx}, 1");
        let _ = writeln!(self.body, "  store i64 {next_idx}, ptr {idx_slot}");
        let _ = writeln!(self.body, "  br label %{head}");
        let _ = writeln!(self.body, "{done}:");
    }

    // ====== emit_sizeof_type ====== //
    pub fn emit_sizeof_type(&mut self, llvm_type: &str) -> String {
        let gep = self.next_value();
        let size = self.next_value();
        let _ = writeln!(
            self.body,
            "  {gep} = getelementptr {llvm_type}, ptr null, i32 1"
        );
        let _ = writeln!(self.body, "  {size} = ptrtoint ptr {gep} to i64");
        size
    }

    // ====== emit_list_builtin ====== //
    pub fn emit_list_builtin(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        builtin: crate::intermediate_representation::BuiltinFunction,
        arguments: &[usize],
        span: Span,
    ) -> Result<(), Diagnostic> {
        use crate::intermediate_representation::BuiltinFunction;
        match (builtin, arguments) {
            (BuiltinFunction::ListNew, []) => {
                let _ = writeln!(self.body, "  call void @hpl_list_new(ptr %t{target})");
                Ok(())
            }
            (BuiltinFunction::ListLen, [list_id]) => {
                let list_ptr = self.read_temp_address(*list_id);
                let len = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {len} = call i32 @hpl_list_len(ptr {list_ptr})"
                );
                let _ = writeln!(self.body, "  store i32 {len}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::ListPush, [list_id, val_id]) => {
                let PrimitiveType::List(element) = graph.temporaries[*list_id] else {
                    return Err(create_error(CodegenError::Unsupported, span));
                };
                let elem_type = element.to_primitive_type();
                let elem_llvm = read_llvm_type(elem_type, span)?;
                let elem_size = self.emit_sizeof_type(&elem_llvm);
                let list_ptr = self.read_temp_address(*list_id);
                let val = self.load_temp(graph, *val_id, span)?;
                let slot = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {slot} = call ptr @hpl_list_push_slot(ptr {list_ptr}, i64 {elem_size})"
                );
                let _ = writeln!(self.body, "  store {elem_llvm} {val}, ptr {slot}");
                Ok(())
            }
            (BuiltinFunction::ListPop, [list_id]) => {
                let PrimitiveType::List(element) = graph.temporaries[*list_id] else {
                    return Err(create_error(CodegenError::Unsupported, span));
                };
                let elem_type = element.to_primitive_type();
                let elem_llvm = read_llvm_type(elem_type, span)?;
                let elem_size = self.emit_sizeof_type(&elem_llvm);
                let list_ptr = self.read_temp_address(*list_id);
                let elem_ptr = self.next_value();
                let val = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {elem_ptr} = call ptr @hpl_list_pop_ptr(ptr {list_ptr}, i64 {elem_size})"
                );
                let _ = writeln!(self.body, "  {val} = load {elem_llvm}, ptr {elem_ptr}");
                let _ = writeln!(self.body, "  store {elem_llvm} {val}, ptr %t{target}");
                Ok(())
            }
            _ => Err(create_error(CodegenError::Unsupported, span)),
        }
    }

    // ====== emit_function_drops ====== //
    pub fn emit_function_drops(&mut self, owner: Option<usize>) {
        let Some(function_index) = owner else {
            return;
        };
        let owned_drops: Vec<(usize, PrimitiveType)> = self
            .program
            .bindings
            .iter()
            .enumerate()
            .filter(|(_, binding)| {
                binding.access == AccessMode::Owned
                    && type_needs_drop(self.program, binding.value_type)
                    && matches!(
                        binding.owner,
                        crate::intermediate_representation::BindingOwner::Local(id)
                            | crate::intermediate_representation::BindingOwner::Parameter(id)
                            if id == function_index
                    )
            })
            .map(|(id, binding)| (id, binding.value_type))
            .collect();
        for (binding_id, value_type) in owned_drops {
            let slot = format!("%b{binding_id}");
            self.emit_drop_value(&slot, value_type);
        }
    }
}
