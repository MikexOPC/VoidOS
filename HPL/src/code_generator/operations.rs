use super::emitter::LlvmEmitter;
use super::types::{
    create_error, read_float_llvm_type, read_integer_bits, read_integer_llvm_type, read_llvm_type,
    read_overflow_intrinsic,
};
use crate::diagnostics::{CodegenError, Diagnostic, Span};
use crate::integer_kind::{FloatKind, IntegerKind};
use crate::intermediate_representation::control_flow::ControlFlowGraph;
use crate::intermediate_representation::{
    AccessMode, BinaryOperator, BuiltinFunction, CallTarget, Constant, ExpressionKind,
    PrimitiveType,
};
use std::fmt::Write;

impl LlvmEmitter<'_> {
    // ====== emit_checked_negate ====== //
    pub fn emit_checked_negate(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        operand: usize,
        span: Span,
    ) -> Result<(), Diagnostic> {
        match graph.temporaries[target] {
            PrimitiveType::Integer(kind) => {
                let value = self.load_temp(graph, operand, span)?;
                let result = self.emit_overflow_op("sub", kind, "0", &value);
                let llvm_type = read_integer_llvm_type(kind);
                let _ = writeln!(self.body, "  store {llvm_type} {result}, ptr %t{target}");
                Ok(())
            }
            PrimitiveType::Float(kind) => {
                let value = self.load_temp(graph, operand, span)?;
                let llvm_type = read_float_llvm_type(kind);
                let result = self.next_value();
                let _ = writeln!(self.body, "  {result} = fneg {llvm_type} {value}");
                let _ = writeln!(self.body, "  store {llvm_type} {result}, ptr %t{target}");
                Ok(())
            }
            _ => Err(create_error(CodegenError::Unsupported, span)),
        }
    }

    // ====== emit_logical_not ====== //
    pub fn emit_logical_not(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        operand: usize,
        span: Span,
    ) -> Result<(), Diagnostic> {
        let value = self.load_temp(graph, operand, span)?;
        let result = self.next_value();
        let _ = writeln!(self.body, "  {result} = xor i1 {value}, true");
        let _ = writeln!(self.body, "  store i1 {result}, ptr %t{target}");
        Ok(())
    }

    // ====== emit_bitwise_not ====== //
    pub fn emit_bitwise_not(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        operand: usize,
        span: Span,
    ) -> Result<(), Diagnostic> {
        let PrimitiveType::Integer(kind) = graph.temporaries[target] else {
            return Err(create_error(CodegenError::Unsupported, span));
        };
        let value = self.load_temp(graph, operand, span)?;
        let llvm_type = read_integer_llvm_type(kind);
        let result = self.next_value();
        let _ = writeln!(self.body, "  {result} = xor {llvm_type} {value}, -1");
        let _ = writeln!(self.body, "  store {llvm_type} {result}, ptr %t{target}");
        Ok(())
    }

    // ====== emit_checked_increment ====== //
    pub fn emit_checked_increment(&mut self, binding: usize, span: Span) -> Result<(), Diagnostic> {
        let PrimitiveType::Integer(kind) = self.program.bindings[binding].value_type else {
            return Err(create_error(CodegenError::Unsupported, span));
        };
        let llvm_type = read_integer_llvm_type(kind);
        let ptr = self.binding_pointer(binding);
        let current = self.next_value();
        let _ = writeln!(self.body, "  {current} = load {llvm_type}, ptr {ptr}");
        let next = self.emit_overflow_op("add", kind, &current, "1");
        let _ = writeln!(self.body, "  store {llvm_type} {next}, ptr {ptr}");
        Ok(())
    }

    // ====== emit_binary ====== //
    pub fn emit_binary(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        operator: BinaryOperator,
        operands: (usize, usize),
        span: Span,
    ) -> Result<(), Diagnostic> {
        let (left_id, right_id) = operands;
        let left_type = graph.temporaries[left_id];
        let left = self.load_temp(graph, left_id, span)?;
        let right = self.load_temp(graph, right_id, span)?;
        match operator {
            BinaryOperator::CheckedAdd
            | BinaryOperator::CheckedSubtract
            | BinaryOperator::CheckedMultiply
            | BinaryOperator::CheckedDivide
                if matches!(left_type, PrimitiveType::Float(_)) =>
            {
                let PrimitiveType::Float(kind) = left_type else {
                    return Err(create_error(CodegenError::Unsupported, span));
                };
                let op_name = match operator {
                    BinaryOperator::CheckedAdd => "fadd",
                    BinaryOperator::CheckedSubtract => "fsub",
                    BinaryOperator::CheckedMultiply => "fmul",
                    _ => "fdiv",
                };
                let llvm_type = read_float_llvm_type(kind);
                let result = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {result} = {op_name} {llvm_type} {left}, {right}"
                );
                let _ = writeln!(self.body, "  store {llvm_type} {result}, ptr %t{target}");
                Ok(())
            }
            BinaryOperator::CheckedAdd
            | BinaryOperator::CheckedSubtract
            | BinaryOperator::CheckedMultiply => {
                let PrimitiveType::Integer(kind) = left_type else {
                    return Err(create_error(CodegenError::Unsupported, span));
                };
                let op_name = match operator {
                    BinaryOperator::CheckedAdd => "add",
                    BinaryOperator::CheckedSubtract => "sub",
                    _ => "mul",
                };
                let result = self.emit_overflow_op(op_name, kind, &left, &right);
                let llvm_type = read_integer_llvm_type(kind);
                let _ = writeln!(self.body, "  store {llvm_type} {result}, ptr %t{target}");
                Ok(())
            }
            BinaryOperator::CheckedDivide => {
                let PrimitiveType::Integer(kind) = left_type else {
                    return Err(create_error(CodegenError::Unsupported, span));
                };
                let result = self.emit_checked_div_or_rem(kind, &left, &right, false);
                let llvm_type = read_integer_llvm_type(kind);
                let _ = writeln!(self.body, "  store {llvm_type} {result}, ptr %t{target}");
                Ok(())
            }
            BinaryOperator::CheckedRemainder => {
                let PrimitiveType::Integer(kind) = left_type else {
                    return Err(create_error(CodegenError::Unsupported, span));
                };
                let result = self.emit_checked_div_or_rem(kind, &left, &right, true);
                let llvm_type = read_integer_llvm_type(kind);
                let _ = writeln!(self.body, "  store {llvm_type} {result}, ptr %t{target}");
                Ok(())
            }
            BinaryOperator::BitwiseAnd | BinaryOperator::BitwiseXor | BinaryOperator::BitwiseOr => {
                let PrimitiveType::Integer(kind) = left_type else {
                    return Err(create_error(CodegenError::Unsupported, span));
                };
                let op_name = match operator {
                    BinaryOperator::BitwiseAnd => "and",
                    BinaryOperator::BitwiseXor => "xor",
                    _ => "or",
                };
                let llvm_type = read_integer_llvm_type(kind);
                let result = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {result} = {op_name} {llvm_type} {left}, {right}"
                );
                let _ = writeln!(self.body, "  store {llvm_type} {result}, ptr %t{target}");
                Ok(())
            }
            BinaryOperator::CheckedShiftLeft | BinaryOperator::CheckedShiftRight => {
                let PrimitiveType::Integer(kind) = left_type else {
                    return Err(create_error(CodegenError::Unsupported, span));
                };
                let is_right = operator == BinaryOperator::CheckedShiftRight;
                let result = self.emit_checked_shift(kind, &left, &right, is_right);
                let llvm_type = read_integer_llvm_type(kind);
                let _ = writeln!(self.body, "  store {llvm_type} {result}, ptr %t{target}");
                Ok(())
            }
            _ => self.emit_comparison(
                target,
                operator,
                left_type,
                (left_id, right_id),
                (&left, &right),
                span,
            ),
        }
    }

    // ====== emit_overflow_op ====== //
    fn emit_overflow_op(
        &mut self,
        op_name: &str,
        kind: IntegerKind,
        left: &str,
        right: &str,
    ) -> String {
        let llvm_type = read_integer_llvm_type(kind);
        let intrinsic = read_overflow_intrinsic(op_name, kind);
        self.register_overflow_intrinsic(&intrinsic, llvm_type);
        let pair = self.next_value();
        let value = self.next_value();
        let overflow = self.next_value();
        let trap_label = self.next_block("ovf_trap");
        let ok_label = self.next_block("ovf_ok");
        let _ = writeln!(
            self.body,
            "  {pair} = call {{{llvm_type}, i1}} @{intrinsic}({llvm_type} {left}, {llvm_type} {right})"
        );
        let _ = writeln!(
            self.body,
            "  {value} = extractvalue {{{llvm_type}, i1}} {pair}, 0"
        );
        let _ = writeln!(
            self.body,
            "  {overflow} = extractvalue {{{llvm_type}, i1}} {pair}, 1"
        );
        let _ = writeln!(
            self.body,
            "  br i1 {overflow}, label %{trap_label}, label %{ok_label}"
        );
        let _ = writeln!(self.body, "{trap_label}:");
        let _ = writeln!(self.body, "  call void @hpl_trap()");
        let _ = writeln!(self.body, "  unreachable");
        let _ = writeln!(self.body, "{ok_label}:");
        value
    }

    // ====== emit_checked_div_or_rem ====== //
    fn emit_checked_div_or_rem(
        &mut self,
        kind: IntegerKind,
        left: &str,
        right: &str,
        is_remainder: bool,
    ) -> String {
        let llvm_type = read_integer_llvm_type(kind);
        let is_zero = self.next_value();
        let trap_label = self.next_block("div_trap");
        let ok_label = self.next_block("div_ok");
        let _ = writeln!(self.body, "  {is_zero} = icmp eq {llvm_type} {right}, 0");
        let bad = if kind.is_signed() {
            let is_min = self.next_value();
            let is_neg_one = self.next_value();
            let is_ovf = self.next_value();
            let combined = self.next_value();
            let min = kind.read_minimum();
            let _ = writeln!(self.body, "  {is_min} = icmp eq {llvm_type} {left}, {min}");
            let _ = writeln!(
                self.body,
                "  {is_neg_one} = icmp eq {llvm_type} {right}, -1"
            );
            let _ = writeln!(self.body, "  {is_ovf} = and i1 {is_min}, {is_neg_one}");
            let _ = writeln!(self.body, "  {combined} = or i1 {is_zero}, {is_ovf}");
            combined
        } else {
            is_zero
        };
        let _ = writeln!(
            self.body,
            "  br i1 {bad}, label %{trap_label}, label %{ok_label}"
        );
        let _ = writeln!(self.body, "{trap_label}:");
        let _ = writeln!(self.body, "  call void @hpl_trap()");
        let _ = writeln!(self.body, "  unreachable");
        let _ = writeln!(self.body, "{ok_label}:");
        let result = self.next_value();
        let instruction = match (kind.is_signed(), is_remainder) {
            (true, false) => "sdiv",
            (false, false) => "udiv",
            (true, true) => "srem",
            (false, true) => "urem",
        };
        let _ = writeln!(
            self.body,
            "  {result} = {instruction} {llvm_type} {left}, {right}"
        );
        result
    }

    // ====== emit_checked_shift ====== //
    fn emit_checked_shift(
        &mut self,
        kind: IntegerKind,
        left: &str,
        right: &str,
        is_right: bool,
    ) -> String {
        let llvm_type = read_integer_llvm_type(kind);
        let bits = read_integer_bits(kind);
        let bad = self.next_value();
        let trap_label = self.next_block("sh_trap");
        let ok_label = self.next_block("sh_ok");
        let _ = writeln!(self.body, "  {bad} = icmp uge {llvm_type} {right}, {bits}");
        let _ = writeln!(
            self.body,
            "  br i1 {bad}, label %{trap_label}, label %{ok_label}"
        );
        let _ = writeln!(self.body, "{trap_label}:");
        let _ = writeln!(self.body, "  call void @hpl_trap()");
        let _ = writeln!(self.body, "  unreachable");
        let _ = writeln!(self.body, "{ok_label}:");
        let result = self.next_value();
        let instruction = match (is_right, kind.is_signed()) {
            (false, _) => "shl",
            (true, true) => "ashr",
            (true, false) => "lshr",
        };
        let _ = writeln!(
            self.body,
            "  {result} = {instruction} {llvm_type} {left}, {right}"
        );
        result
    }

    // ====== emit_comparison ====== //
    fn emit_comparison(
        &mut self,
        target: usize,
        operator: BinaryOperator,
        operand_type: PrimitiveType,
        operand_ids: (usize, usize),
        operands: (&str, &str),
        span: Span,
    ) -> Result<(), Diagnostic> {
        let (left, right) = operands;
        if operand_type == PrimitiveType::String {
            let left_ptr = self.next_value();
            let right_ptr = self.next_value();
            let cmp = self.next_value();
            let result = self.next_value();
            let pred = match operator {
                BinaryOperator::Equal => "eq",
                BinaryOperator::NotEqual => "ne",
                _ => return Err(create_error(CodegenError::Unsupported, span)),
            };
            let _ = writeln!(
                self.body,
                "  {left_ptr} = extractvalue %hpl.string {left}, 0"
            );
            let _ = writeln!(
                self.body,
                "  {right_ptr} = extractvalue %hpl.string {right}, 0"
            );
            let _ = writeln!(
                self.body,
                "  {cmp} = call i32 @strcmp(ptr {left_ptr}, ptr {right_ptr})"
            );
            let left_slot = format!("%t{}", operand_ids.0);
            let right_slot = format!("%t{}", operand_ids.1);
            self.emit_drop_value(&left_slot, PrimitiveType::String);
            self.emit_drop_value(&right_slot, PrimitiveType::String);
            let _ = writeln!(self.body, "  {result} = icmp {pred} i32 {cmp}, 0");
            let _ = writeln!(self.body, "  store i1 {result}, ptr %t{target}");
            return Ok(());
        }
        if let PrimitiveType::Float(kind) = operand_type {
            let llvm_type = read_float_llvm_type(kind);
            let pred = match operator {
                BinaryOperator::Equal => "oeq",
                BinaryOperator::NotEqual => "une",
                BinaryOperator::Less => "olt",
                BinaryOperator::LessOrEqual => "ole",
                BinaryOperator::Greater => "ogt",
                BinaryOperator::GreaterOrEqual => "oge",
                _ => return Err(create_error(CodegenError::Unsupported, span)),
            };
            let result = self.next_value();
            let _ = writeln!(
                self.body,
                "  {result} = fcmp {pred} {llvm_type} {left}, {right}"
            );
            let _ = writeln!(self.body, "  store i1 {result}, ptr %t{target}");
            return Ok(());
        }
        let llvm_type = read_llvm_type(operand_type, span)?;
        let is_signed = matches!(operand_type, PrimitiveType::Integer(kind) if kind.is_signed());
        let pred = match operator {
            BinaryOperator::Equal => "eq",
            BinaryOperator::NotEqual => "ne",
            BinaryOperator::Less => {
                if is_signed {
                    "slt"
                } else {
                    "ult"
                }
            }
            BinaryOperator::LessOrEqual => {
                if is_signed {
                    "sle"
                } else {
                    "ule"
                }
            }
            BinaryOperator::Greater => {
                if is_signed {
                    "sgt"
                } else {
                    "ugt"
                }
            }
            BinaryOperator::GreaterOrEqual => {
                if is_signed {
                    "sge"
                } else {
                    "uge"
                }
            }
            _ => return Err(create_error(CodegenError::Unsupported, span)),
        };
        let result = self.next_value();
        let _ = writeln!(
            self.body,
            "  {result} = icmp {pred} {llvm_type} {left}, {right}"
        );
        let _ = writeln!(self.body, "  store i1 {result}, ptr %t{target}");
        Ok(())
    }

    // ====== emit_call ====== //
    pub fn emit_call(
        &mut self,
        graph: &ControlFlowGraph,
        call: (usize, CallTarget, &[usize], usize),
        span: Span,
    ) -> Result<(), Diagnostic> {
        let (target, callee, arguments, origin) = call;
        match callee {
            CallTarget::Function(function_id) => {
                self.emit_user_call(graph, target, function_id, arguments, span)
            }
            CallTarget::Builtin(BuiltinFunction::Print) => {
                self.emit_print_call(graph, arguments, origin, span)
            }
            CallTarget::Builtin(BuiltinFunction::ConvertInteger(dest)) => {
                self.emit_integer_conversion(graph, target, dest, arguments, span)
            }
            CallTarget::Builtin(BuiltinFunction::ConvertFloat(dest)) => {
                self.emit_float_conversion(graph, target, dest, arguments, span)
            }
            CallTarget::Builtin(BuiltinFunction::ReadLine) => {
                let _ = writeln!(self.body, "  call void @hpl_getline(ptr %t{target})");
                Ok(())
            }
            CallTarget::Builtin(BuiltinFunction::ParseInteger(dest)) => {
                self.emit_parse_integer(graph, target, dest, arguments, span)
            }
            CallTarget::Builtin(builtin) if builtin.is_buffer_operation() => {
                self.emit_buffer_builtin(graph, target, builtin, arguments, span)
            }
            CallTarget::Builtin(builtin) if builtin.is_list_operation() => {
                self.emit_list_builtin(graph, target, builtin, arguments, span)
            }
            CallTarget::Builtin(builtin) if builtin.is_ui_operation() => {
                self.emit_ui_builtin(graph, target, builtin, arguments, span)
            }
            CallTarget::Builtin(builtin) if builtin.is_std_operation() => {
                self.emit_std_builtin(graph, target, builtin, arguments, span)
            }
            CallTarget::Builtin(_) => Err(create_error(CodegenError::Unsupported, span)),
        }
    }

    // ====== emit_user_call ====== //
    fn emit_user_call(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        function_id: usize,
        arguments: &[usize],
        span: Span,
    ) -> Result<(), Diagnostic> {
        let mut rendered_args = String::new();
        for (pos, &arg_id) in arguments.iter().enumerate() {
            if pos > 0 {
                rendered_args.push_str(", ");
            }
            let param_binding = self.program.functions[function_id].parameters[pos];
            if self.program.bindings[param_binding].access != AccessMode::Owned {
                let ptr = self.next_value();
                let _ = writeln!(self.body, "  {ptr} = load ptr, ptr %t{arg_id}");
                let _ = write!(rendered_args, "ptr {ptr}");
            } else {
                let llvm_type = read_llvm_type(graph.temporaries[arg_id], span)?;
                let value = self.load_temp(graph, arg_id, span)?;
                let _ = write!(rendered_args, "{llvm_type} {value}");
            }
        }
        let result_type = self.program.functions[function_id].result_type;
        let return_llvm = read_llvm_type(result_type, span)?;
        if result_type == PrimitiveType::Void {
            let _ = writeln!(
                self.body,
                "  call void @hpl_fn_{function_id}({rendered_args})"
            );
        } else {
            let result = self.next_value();
            let _ = writeln!(
                self.body,
                "  {result} = call {return_llvm} @hpl_fn_{function_id}({rendered_args})"
            );
            let _ = writeln!(self.body, "  store {return_llvm} {result}, ptr %t{target}");
        }
        Ok(())
    }

    // ====== emit_print_call ====== //
    fn emit_print_call(
        &mut self,
        graph: &ControlFlowGraph,
        arguments: &[usize],
        origin: usize,
        span: Span,
    ) -> Result<(), Diagnostic> {
        let ExpressionKind::Call {
            arguments: ir_args, ..
        } = &self.program.expressions[origin].kind
        else {
            return Err(create_error(CodegenError::Unsupported, span));
        };
        let ExpressionKind::Constant(Constant::String(format_text)) =
            &self.program.expressions[ir_args[0]].kind
        else {
            return Err(create_error(CodegenError::Unsupported, span));
        };
        let value_args = &arguments[1..];
        let c_format = translate_print_format(format_text, graph, value_args, span)?;
        let format_id = self.intern_string(&c_format);
        let mut call_args = format!("ptr @str.{format_id}");
        for &arg_id in value_args {
            match graph.temporaries[arg_id] {
                PrimitiveType::String => {
                    let val = self.load_temp(graph, arg_id, span)?;
                    let cstr = self.next_value();
                    let _ = writeln!(self.body, "  {cstr} = extractvalue %hpl.string {val}, 0");
                    let _ = write!(call_args, ", ptr {cstr}");
                }
                PrimitiveType::Integer(kind) => {
                    let val = self.load_temp(graph, arg_id, span)?;
                    let wide = self.widen_to_i64(kind, &val);
                    let _ = write!(call_args, ", i64 {wide}");
                }
                PrimitiveType::Float(kind) => {
                    let val = self.load_temp(graph, arg_id, span)?;
                    let as_double = if kind == FloatKind::F32 {
                        let promoted = self.next_value();
                        let _ = writeln!(self.body, "  {promoted} = fpext float {val} to double");
                        promoted
                    } else {
                        val
                    };
                    let _ = write!(call_args, ", double {as_double}");
                }
                PrimitiveType::Char => {
                    let val = self.load_temp(graph, arg_id, span)?;
                    let buf = self.next_value();
                    let _ = writeln!(self.body, "  {buf} = alloca [5 x i8]");
                    let _ = writeln!(
                        self.body,
                        "  call void @hpl_char_to_utf8(i32 {val}, ptr {buf})"
                    );
                    let _ = write!(call_args, ", ptr {buf}");
                }
                _ => return Err(create_error(CodegenError::Unsupported, span)),
            }
        }
        let _ = writeln!(self.body, "  call i32 (ptr, ...) @printf({call_args})");
        for &arg_id in value_args {
            if graph.temporaries[arg_id] == PrimitiveType::String {
                let slot = format!("%t{arg_id}");
                self.emit_drop_value(&slot, PrimitiveType::String);
            }
        }
        Ok(())
    }

    // ====== widen_to_i64 ====== //
    fn widen_to_i64(&mut self, kind: IntegerKind, value: &str) -> String {
        if read_integer_bits(kind) == 64 {
            return value.to_owned();
        }
        let llvm_type = read_integer_llvm_type(kind);
        let cast = if kind.is_signed() { "sext" } else { "zext" };
        let wide = self.next_value();
        let _ = writeln!(self.body, "  {wide} = {cast} {llvm_type} {value} to i64");
        wide
    }

    // ====== emit_integer_conversion ====== //
    fn emit_integer_conversion(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        dest: IntegerKind,
        arguments: &[usize],
        span: Span,
    ) -> Result<(), Diagnostic> {
        let [arg_id] = arguments else {
            return Err(create_error(CodegenError::Unsupported, span));
        };
        let dst_llvm = read_integer_llvm_type(dest);
        match graph.temporaries[*arg_id] {
            PrimitiveType::Integer(source) => {
                let value = self.load_temp(graph, *arg_id, span)?;
                let src_llvm = read_integer_llvm_type(source);
                self.emit_conversion_bounds_check(source, dest, &value);
                let src_bits = read_integer_bits(source);
                let dst_bits = read_integer_bits(dest);
                let converted = if src_bits == dst_bits {
                    value
                } else {
                    let out = self.next_value();
                    let op = if dst_bits < src_bits {
                        "trunc"
                    } else if source.is_signed() {
                        "sext"
                    } else {
                        "zext"
                    };
                    let _ = writeln!(self.body, "  {out} = {op} {src_llvm} {value} to {dst_llvm}");
                    out
                };
                let _ = writeln!(self.body, "  store {dst_llvm} {converted}, ptr %t{target}");
                Ok(())
            }
            PrimitiveType::Float(source) => {
                let value = self.load_temp(graph, *arg_id, span)?;
                let as_double = if source == FloatKind::F32 {
                    let promoted = self.next_value();
                    let _ = writeln!(self.body, "  {promoted} = fpext float {value} to double");
                    promoted
                } else {
                    value
                };
                let raw = self.next_value();
                if dest.is_signed() {
                    let min_val = dest.read_minimum();
                    let max_val = dest.read_maximum();
                    let _ = writeln!(
                        self.body,
                        "  {raw} = call i64 @hpl_f64_to_signed(double {as_double}, i64 {min_val}, i64 {max_val})"
                    );
                } else {
                    let max_val = dest.read_maximum() as u64 as i64;
                    let _ = writeln!(
                        self.body,
                        "  {raw} = call i64 @hpl_f64_to_unsigned(double {as_double}, i64 {max_val})"
                    );
                }
                let final_val = if read_integer_bits(dest) == 64 {
                    raw
                } else {
                    let narrowed = self.next_value();
                    let _ = writeln!(self.body, "  {narrowed} = trunc i64 {raw} to {dst_llvm}");
                    narrowed
                };
                let _ = writeln!(self.body, "  store {dst_llvm} {final_val}, ptr %t{target}");
                Ok(())
            }
            PrimitiveType::Char if dest == IntegerKind::U32 => {
                let value = self.load_temp(graph, *arg_id, span)?;
                let _ = writeln!(self.body, "  store i32 {value}, ptr %t{target}");
                Ok(())
            }
            _ => Err(create_error(CodegenError::Unsupported, span)),
        }
    }

    // ====== emit_float_conversion ====== //
    fn emit_float_conversion(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        dest: FloatKind,
        arguments: &[usize],
        span: Span,
    ) -> Result<(), Diagnostic> {
        let [arg_id] = arguments else {
            return Err(create_error(CodegenError::Unsupported, span));
        };
        let dst_llvm = read_float_llvm_type(dest);
        let value = self.load_temp(graph, *arg_id, span)?;
        let converted = match graph.temporaries[*arg_id] {
            PrimitiveType::Integer(source) => {
                let src_llvm = read_integer_llvm_type(source);
                let op = if source.is_signed() {
                    "sitofp"
                } else {
                    "uitofp"
                };
                let out = self.next_value();
                let _ = writeln!(self.body, "  {out} = {op} {src_llvm} {value} to {dst_llvm}");
                out
            }
            PrimitiveType::Float(source) if source == dest => value,
            PrimitiveType::Float(FloatKind::F32) => {
                let out = self.next_value();
                let _ = writeln!(self.body, "  {out} = fpext float {value} to double");
                out
            }
            PrimitiveType::Float(FloatKind::F64) => {
                let out = self.next_value();
                let _ = writeln!(self.body, "  {out} = fptrunc double {value} to float");
                out
            }
            _ => return Err(create_error(CodegenError::Unsupported, span)),
        };
        let _ = writeln!(self.body, "  store {dst_llvm} {converted}, ptr %t{target}");
        Ok(())
    }

    // ====== emit_conversion_bounds_check ====== //
    fn emit_conversion_bounds_check(
        &mut self,
        source: IntegerKind,
        dest: IntegerKind,
        value: &str,
    ) {
        let src_llvm = read_integer_llvm_type(source);
        let src_min = source.read_minimum();
        let src_max = source.read_maximum();
        let dst_min = dest.read_minimum();
        let dst_max = dest.read_maximum();
        let mut checks = Vec::new();
        if src_min < dst_min {
            let cmp = self.next_value();
            let pred = if source.is_signed() { "slt" } else { "ult" };
            let _ = writeln!(
                self.body,
                "  {cmp} = icmp {pred} {src_llvm} {value}, {dst_min}"
            );
            checks.push(cmp);
        }
        if src_max > dst_max {
            let cmp = self.next_value();
            let pred = if source.is_signed() { "sgt" } else { "ugt" };
            let _ = writeln!(
                self.body,
                "  {cmp} = icmp {pred} {src_llvm} {value}, {dst_max}"
            );
            checks.push(cmp);
        }
        let Some(first) = checks.first().cloned() else {
            return;
        };
        let bad = if let Some(second) = checks.get(1) {
            let combined = self.next_value();
            let _ = writeln!(self.body, "  {combined} = or i1 {first}, {second}");
            combined
        } else {
            first
        };
        let trap_label = self.next_block("conv_trap");
        let ok_label = self.next_block("conv_ok");
        let _ = writeln!(
            self.body,
            "  br i1 {bad}, label %{trap_label}, label %{ok_label}"
        );
        let _ = writeln!(self.body, "{trap_label}:");
        let _ = writeln!(self.body, "  call void @hpl_trap()");
        let _ = writeln!(self.body, "  unreachable");
        let _ = writeln!(self.body, "{ok_label}:");
    }

    // ====== emit_parse_integer ====== //
    fn emit_parse_integer(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        dest: IntegerKind,
        arguments: &[usize],
        span: Span,
    ) -> Result<(), Diagnostic> {
        let [arg_id] = arguments else {
            return Err(create_error(CodegenError::Unsupported, span));
        };
        let text_val = self.load_temp(graph, *arg_id, span)?;
        let cstr = self.next_value();
        let _ = writeln!(
            self.body,
            "  {cstr} = extractvalue %hpl.string {text_val}, 0"
        );
        let parsed = self.emit_parse_text_to_kind(&cstr, dest);
        let slot = format!("%t{arg_id}");
        self.emit_drop_value(&slot, PrimitiveType::String);
        let dst_llvm = read_integer_llvm_type(dest);
        let _ = writeln!(self.body, "  store {dst_llvm} {parsed}, ptr %t{target}");
        Ok(())
    }

    // ====== emit_read_into ====== //
    pub fn emit_read_into(&mut self, binding: usize, span: Span) -> Result<(), Diagnostic> {
        let value_type = self.program.bindings[binding].value_type;
        let ptr = self.binding_pointer(binding);
        let temp_str = self.next_value();
        let _ = writeln!(self.body, "  {temp_str} = alloca %hpl.string");
        let _ = writeln!(self.body, "  call void @hpl_getline(ptr {temp_str})");
        match value_type {
            PrimitiveType::String => {
                self.emit_drop_value(&ptr, PrimitiveType::String);
                let val = self.next_value();
                let _ = writeln!(self.body, "  {val} = load %hpl.string, ptr {temp_str}");
                let _ = writeln!(self.body, "  store %hpl.string {val}, ptr {ptr}");
                Ok(())
            }
            PrimitiveType::Integer(kind) => {
                let str_val = self.next_value();
                let cstr = self.next_value();
                let _ = writeln!(self.body, "  {str_val} = load %hpl.string, ptr {temp_str}");
                let _ = writeln!(
                    self.body,
                    "  {cstr} = extractvalue %hpl.string {str_val}, 0"
                );
                let parsed = self.emit_parse_text_to_kind(&cstr, kind);
                self.emit_drop_value(&temp_str, PrimitiveType::String);
                let llvm_type = read_integer_llvm_type(kind);
                let _ = writeln!(self.body, "  store {llvm_type} {parsed}, ptr {ptr}");
                Ok(())
            }
            _ => Err(create_error(CodegenError::Unsupported, span)),
        }
    }

    // ====== emit_parse_text_to_kind ====== //
    fn emit_parse_text_to_kind(&mut self, text: &str, dest: IntegerKind) -> String {
        let raw = self.next_value();
        if dest.is_signed() {
            let min_val = dest.read_minimum();
            let max_val = dest.read_maximum();
            let _ = writeln!(
                self.body,
                "  {raw} = call i64 @hpl_parse_signed(ptr {text}, i64 {min_val}, i64 {max_val})"
            );
        } else {
            let max_val = dest.read_maximum() as u64 as i64;
            let _ = writeln!(
                self.body,
                "  {raw} = call i64 @hpl_parse_unsigned(ptr {text}, i64 {max_val})"
            );
        }
        if read_integer_bits(dest) == 64 {
            return raw;
        }
        let narrowed = self.next_value();
        let dst_llvm = read_integer_llvm_type(dest);
        let _ = writeln!(self.body, "  {narrowed} = trunc i64 {raw} to {dst_llvm}");
        narrowed
    }

    // ====== emit_buffer_builtin ====== //
    fn emit_buffer_builtin(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        builtin: BuiltinFunction,
        arguments: &[usize],
        span: Span,
    ) -> Result<(), Diagnostic> {
        match (builtin, arguments) {
            (BuiltinFunction::BufferNew, [len_id]) => {
                let len = self.load_temp(graph, *len_id, span)?;
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_buffer_new(ptr %t{target}, i32 {len})"
                );
                Ok(())
            }
            (BuiltinFunction::BufferLen, [buf_id]) => {
                let buf_ptr = self.next_value();
                let len = self.next_value();
                let _ = writeln!(self.body, "  {buf_ptr} = load ptr, ptr %t{buf_id}");
                let _ = writeln!(
                    self.body,
                    "  {len} = call i32 @hpl_buffer_len(ptr {buf_ptr})"
                );
                let _ = writeln!(self.body, "  store i32 {len}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::BufferGet, [buf_id, idx_id]) => {
                let buf_ptr = self.next_value();
                let idx = self.load_temp(graph, *idx_id, span)?;
                let byte = self.next_value();
                let _ = writeln!(self.body, "  {buf_ptr} = load ptr, ptr %t{buf_id}");
                let _ = writeln!(
                    self.body,
                    "  {byte} = call i8 @hpl_buffer_get(ptr {buf_ptr}, i32 {idx})"
                );
                let _ = writeln!(self.body, "  store i8 {byte}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::BufferSet, [buf_id, idx_id, val_id]) => {
                let buf_ptr = self.next_value();
                let idx = self.load_temp(graph, *idx_id, span)?;
                let val = self.load_temp(graph, *val_id, span)?;
                let _ = writeln!(self.body, "  {buf_ptr} = load ptr, ptr %t{buf_id}");
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_buffer_set(ptr {buf_ptr}, i32 {idx}, i8 {val})"
                );
                Ok(())
            }
            (BuiltinFunction::BufferCopy, [buf_id]) => {
                let buf_ptr = self.next_value();
                let _ = writeln!(self.body, "  {buf_ptr} = load ptr, ptr %t{buf_id}");
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_buffer_copy(ptr %t{target}, ptr {buf_ptr})"
                );
                Ok(())
            }
            _ => Err(create_error(CodegenError::Unsupported, span)),
        }
    }

    // ====== emit_ui_builtin ====== //
    fn emit_ui_builtin(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        builtin: BuiltinFunction,
        arguments: &[usize],
        span: Span,
    ) -> Result<(), Diagnostic> {
        match (builtin, arguments) {
            (BuiltinFunction::UiOpen, [title_id, w_id, h_id]) => {
                let title_val = self.load_temp(graph, *title_id, span)?;
                let cstr = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {cstr} = extractvalue %hpl.string {title_val}, 0"
                );
                let w = self.load_temp(graph, *w_id, span)?;
                let h = self.load_temp(graph, *h_id, span)?;
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_ui_open(ptr {cstr}, i32 {w}, i32 {h})"
                );
                let slot = format!("%t{title_id}");
                self.emit_drop_value(&slot, PrimitiveType::String);
                Ok(())
            }
            (BuiltinFunction::UiFrame, []) => {
                let raw = self.next_value();
                let flag = self.next_value();
                let _ = writeln!(self.body, "  {raw} = call i32 @hpl_ui_frame()");
                let _ = writeln!(self.body, "  {flag} = icmp ne i32 {raw}, 0");
                let _ = writeln!(self.body, "  store i1 {flag}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::UiClear, [rgb_id]) => {
                let rgb = self.load_temp(graph, *rgb_id, span)?;
                let _ = writeln!(self.body, "  call void @hpl_ui_clear(i32 {rgb})");
                Ok(())
            }
            (BuiltinFunction::UiRect, [x, y, w, h, bg, bd, bc, rad]) => {
                let vals = [x, y, w, h, bg, bd, bc, rad].map(|id| self.load_temp(graph, *id, span));
                let [vx, vy, vw, vh, vbg, vbd, vbc, vrad] = vals;
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_ui_rect(i32 {}, i32 {}, i32 {}, i32 {}, i32 {}, i32 {}, i32 {}, i32 {})",
                    vx?, vy?, vw?, vh?, vbg?, vbd?, vbc?, vrad?
                );
                Ok(())
            }
            (BuiltinFunction::UiButton, [id, x, y, w, h, bg, hbg, bd, bc, hbc, rad]) => {
                let vals = [id, x, y, w, h, bg, hbg, bd, bc, hbc, rad]
                    .map(|arg| self.load_temp(graph, *arg, span));
                let [vid, vx, vy, vw, vh, vbg, vhbg, vbd, vbc, vhbc, vrad] = vals;
                let raw = self.next_value();
                let flag = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {raw} = call i32 @hpl_ui_button(i32 {}, i32 {}, i32 {}, i32 {}, i32 {}, i32 {}, i32 {}, i32 {}, i32 {}, i32 {}, i32 {})",
                    vid?, vx?, vy?, vw?, vh?, vbg?, vhbg?, vbd?, vbc?, vhbc?, vrad?
                );
                let _ = writeln!(self.body, "  {flag} = icmp ne i32 {raw}, 0");
                let _ = writeln!(self.body, "  store i1 {flag}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::UiText, [x, y, w, h, text_id, col, align, font_id, size, weight]) => {
                let vx = self.load_temp(graph, *x, span)?;
                let vy = self.load_temp(graph, *y, span)?;
                let vw = self.load_temp(graph, *w, span)?;
                let vh = self.load_temp(graph, *h, span)?;
                let text_val = self.load_temp(graph, *text_id, span)?;
                let cstr = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {cstr} = extractvalue %hpl.string {text_val}, 0"
                );
                let vcol = self.load_temp(graph, *col, span)?;
                let valign = self.load_temp(graph, *align, span)?;
                let font_val = self.load_temp(graph, *font_id, span)?;
                let fstr = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {fstr} = extractvalue %hpl.string {font_val}, 0"
                );
                let vsize = self.load_temp(graph, *size, span)?;
                let vweight = self.load_temp(graph, *weight, span)?;
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_ui_text(i32 {vx}, i32 {vy}, i32 {vw}, i32 {vh}, ptr {cstr}, i32 {vcol}, i32 {valign}, ptr {fstr}, i32 {vsize}, i32 {vweight})"
                );
                let slot = format!("%t{text_id}");
                self.emit_drop_value(&slot, PrimitiveType::String);
                let fslot = format!("%t{font_id}");
                self.emit_drop_value(&fslot, PrimitiveType::String);
                Ok(())
            }
            (
                BuiltinFunction::UiTextInt,
                [x, y, w, h, text_id, val, col, align, font_id, size, weight],
            ) => {
                let vx = self.load_temp(graph, *x, span)?;
                let vy = self.load_temp(graph, *y, span)?;
                let vw = self.load_temp(graph, *w, span)?;
                let vh = self.load_temp(graph, *h, span)?;
                let text_val = self.load_temp(graph, *text_id, span)?;
                let cstr = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {cstr} = extractvalue %hpl.string {text_val}, 0"
                );
                let vval = self.load_temp(graph, *val, span)?;
                let vcol = self.load_temp(graph, *col, span)?;
                let valign = self.load_temp(graph, *align, span)?;
                let font_val = self.load_temp(graph, *font_id, span)?;
                let fstr = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {fstr} = extractvalue %hpl.string {font_val}, 0"
                );
                let vsize = self.load_temp(graph, *size, span)?;
                let vweight = self.load_temp(graph, *weight, span)?;
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_ui_text_int(i32 {vx}, i32 {vy}, i32 {vw}, i32 {vh}, ptr {cstr}, i32 {vval}, i32 {vcol}, i32 {valign}, ptr {fstr}, i32 {vsize}, i32 {vweight})"
                );
                let slot = format!("%t{text_id}");
                self.emit_drop_value(&slot, PrimitiveType::String);
                let fslot = format!("%t{font_id}");
                self.emit_drop_value(&fslot, PrimitiveType::String);
                Ok(())
            }
            (BuiltinFunction::UiPresent, []) => {
                let _ = writeln!(self.body, "  call void @hpl_ui_present()");
                Ok(())
            }
            (BuiltinFunction::UiClose, []) => {
                let _ = writeln!(self.body, "  call void @hpl_ui_close()");
                Ok(())
            }
            (BuiltinFunction::UiPollKey, []) => {
                let raw = self.next_value();
                let _ = writeln!(self.body, "  {raw} = call i32 @hpl_ui_poll_key()");
                let _ = writeln!(self.body, "  store i32 {raw}, ptr %t{target}");
                Ok(())
            }
            (
                BuiltinFunction::UiTextInput,
                [
                    id, x, y, w, h, bg, fbg, bd, bc, fbc, rad, ph_id, tcol, pcol, font_id, size,
                    weight,
                ],
            ) => {
                let vid = self.load_temp(graph, *id, span)?;
                let vx = self.load_temp(graph, *x, span)?;
                let vy = self.load_temp(graph, *y, span)?;
                let vw = self.load_temp(graph, *w, span)?;
                let vh = self.load_temp(graph, *h, span)?;
                let vbg = self.load_temp(graph, *bg, span)?;
                let vfbg = self.load_temp(graph, *fbg, span)?;
                let vbd = self.load_temp(graph, *bd, span)?;
                let vbc = self.load_temp(graph, *bc, span)?;
                let vfbc = self.load_temp(graph, *fbc, span)?;
                let vrad = self.load_temp(graph, *rad, span)?;
                let ph_val = self.load_temp(graph, *ph_id, span)?;
                let ph_ptr = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {ph_ptr} = extractvalue %hpl.string {ph_val}, 0"
                );
                let vtcol = self.load_temp(graph, *tcol, span)?;
                let vpcol = self.load_temp(graph, *pcol, span)?;
                let font_val = self.load_temp(graph, *font_id, span)?;
                let font_ptr = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {font_ptr} = extractvalue %hpl.string {font_val}, 0"
                );
                let vsize = self.load_temp(graph, *size, span)?;
                let vweight = self.load_temp(graph, *weight, span)?;
                let raw = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {raw} = call i32 @hpl_ui_text_input(i32 {vid}, i32 {vx}, i32 {vy}, i32 {vw}, i32 {vh}, i32 {vbg}, i32 {vfbg}, i32 {vbd}, i32 {vbc}, i32 {vfbc}, i32 {vrad}, ptr {ph_ptr}, i32 {vtcol}, i32 {vpcol}, ptr {font_ptr}, i32 {vsize}, i32 {vweight})"
                );
                let _ = writeln!(self.body, "  store i32 {raw}, ptr %t{target}");
                let pslot = format!("%t{ph_id}");
                self.emit_drop_value(&pslot, PrimitiveType::String);
                let fslot = format!("%t{font_id}");
                self.emit_drop_value(&fslot, PrimitiveType::String);
                Ok(())
            }
            (BuiltinFunction::UiInputGet, [id]) => {
                let vid = self.load_temp(graph, *id, span)?;
                let ptr = self.next_value();
                let s0 = self.next_value();
                let _ = writeln!(self.body, "  {ptr} = call ptr @hpl_ui_input_get(i32 {vid})");
                let _ = writeln!(
                    self.body,
                    "  {s0} = insertvalue %hpl.string zeroinitializer, ptr {ptr}, 0"
                );
                let _ = writeln!(self.body, "  store %hpl.string {s0}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::UiInputSet, [id, text_id]) => {
                let vid = self.load_temp(graph, *id, span)?;
                let text_val = self.load_temp(graph, *text_id, span)?;
                let cstr = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {cstr} = extractvalue %hpl.string {text_val}, 0"
                );
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_ui_input_set(i32 {vid}, ptr {cstr})"
                );
                let slot = format!("%t{text_id}");
                self.emit_drop_value(&slot, PrimitiveType::String);
                Ok(())
            }
            (BuiltinFunction::UiInputFocused, [id]) => {
                let vid = self.load_temp(graph, *id, span)?;
                let raw = self.next_value();
                let flag = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {raw} = call i32 @hpl_ui_input_focused(i32 {vid})"
                );
                let _ = writeln!(self.body, "  {flag} = icmp ne i32 {raw}, 0");
                let _ = writeln!(self.body, "  store i1 {flag}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::UiClipPush, [x, y, w, h]) => {
                let vx = self.load_temp(graph, *x, span)?;
                let vy = self.load_temp(graph, *y, span)?;
                let vw = self.load_temp(graph, *w, span)?;
                let vh = self.load_temp(graph, *h, span)?;
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_ui_clip_push(i32 {vx}, i32 {vy}, i32 {vw}, i32 {vh})"
                );
                Ok(())
            }
            (BuiltinFunction::UiClipPop, []) => {
                let _ = writeln!(self.body, "  call void @hpl_ui_clip_pop()");
                Ok(())
            }
            (BuiltinFunction::UiScrollBegin, [id, x, y, w, h, ch]) => {
                let vid = self.load_temp(graph, *id, span)?;
                let vx = self.load_temp(graph, *x, span)?;
                let vy = self.load_temp(graph, *y, span)?;
                let vw = self.load_temp(graph, *w, span)?;
                let vh = self.load_temp(graph, *h, span)?;
                let vch = self.load_temp(graph, *ch, span)?;
                let raw = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {raw} = call i32 @hpl_ui_scroll_begin(i32 {vid}, i32 {vx}, i32 {vy}, i32 {vw}, i32 {vh}, i32 {vch})"
                );
                let _ = writeln!(self.body, "  store i32 {raw}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::UiScrollEnd, [id, x, y, w, h, ch]) => {
                let vid = self.load_temp(graph, *id, span)?;
                let vx = self.load_temp(graph, *x, span)?;
                let vy = self.load_temp(graph, *y, span)?;
                let vw = self.load_temp(graph, *w, span)?;
                let vh = self.load_temp(graph, *h, span)?;
                let vch = self.load_temp(graph, *ch, span)?;
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_ui_scroll_end(i32 {vid}, i32 {vx}, i32 {vy}, i32 {vw}, i32 {vh}, i32 {vch})"
                );
                Ok(())
            }
            (BuiltinFunction::UiScrollGet, [id]) => {
                let vid = self.load_temp(graph, *id, span)?;
                let raw = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {raw} = call i32 @hpl_ui_scroll_get(i32 {vid})"
                );
                let _ = writeln!(self.body, "  store i32 {raw}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::UiScrollSet, [id, off]) => {
                let vid = self.load_temp(graph, *id, span)?;
                let voff = self.load_temp(graph, *off, span)?;
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_ui_scroll_set(i32 {vid}, i32 {voff})"
                );
                Ok(())
            }
            (
                BuiltinFunction::UiAnimInit | BuiltinFunction::UiMaximizedSize,
                [slot_id, initial_id],
            ) => {
                let slot = self.load_temp(graph, *slot_id, span)?;
                let initial = self.load_temp(graph, *initial_id, span)?;
                let function_name = if builtin == BuiltinFunction::UiMaximizedSize {
                    "hpl_ui_maximized_size"
                } else {
                    "hpl_ui_anim_init"
                };
                let _ = writeln!(
                    self.body,
                    "  call void @{function_name}(i32 {slot}, i32 {initial})"
                );
                Ok(())
            }
            (BuiltinFunction::UiAnimStart, [slot_id, target_id, dur_id]) => {
                let slot = self.load_temp(graph, *slot_id, span)?;
                let target_val = self.load_temp(graph, *target_id, span)?;
                let dur = self.load_temp(graph, *dur_id, span)?;
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_ui_anim_start(i32 {slot}, i32 {target_val}, i32 {dur})"
                );
                Ok(())
            }
            (BuiltinFunction::UiAnimGet, [slot_id]) => {
                let slot = self.load_temp(graph, *slot_id, span)?;
                let result = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {result} = call i32 @hpl_ui_anim_get(i32 {slot})"
                );
                let _ = writeln!(self.body, "  store i32 {result}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::UiWidth, []) => {
                let result = self.next_value();
                let _ = writeln!(self.body, "  {result} = call i32 @hpl_ui_width()");
                let _ = writeln!(self.body, "  store i32 {result}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::UiHeight, []) => {
                let result = self.next_value();
                let _ = writeln!(self.body, "  {result} = call i32 @hpl_ui_height()");
                let _ = writeln!(self.body, "  store i32 {result}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::UiShadow, [x, y, w, h, rad, blur]) => {
                let vals = [x, y, w, h, rad, blur].map(|id| self.load_temp(graph, *id, span));
                let [vx, vy, vw, vh, vrad, vblur] = vals;
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_ui_shadow(i32 {}, i32 {}, i32 {}, i32 {}, i32 {}, i32 {})",
                    vx?, vy?, vw?, vh?, vrad?, vblur?
                );
                Ok(())
            }
            _ => Err(create_error(CodegenError::Unsupported, span)),
        }
    }

    // ====== emit_std_builtin ====== //
    fn emit_std_builtin(
        &mut self,
        graph: &ControlFlowGraph,
        target: usize,
        builtin: BuiltinFunction,
        arguments: &[usize],
        span: Span,
    ) -> Result<(), Diagnostic> {
        match (builtin, arguments) {
            (BuiltinFunction::StrLen, [s_id]) => {
                let cstr = self.extract_cstr(graph, *s_id, span)?;
                let res = self.next_value();
                let _ = writeln!(self.body, "  {res} = call i32 @hpl_str_len(ptr {cstr})");
                self.emit_drop_value(&format!("%t{s_id}"), PrimitiveType::String);
                let _ = writeln!(self.body, "  store i32 {res}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::StrByteAt, [s_id, idx_id]) => {
                let cstr = self.extract_cstr(graph, *s_id, span)?;
                let idx = self.load_temp(graph, *idx_id, span)?;
                let res = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {res} = call i8 @hpl_str_byte_at(ptr {cstr}, i32 {idx})"
                );
                self.emit_drop_value(&format!("%t{s_id}"), PrimitiveType::String);
                let _ = writeln!(self.body, "  store i8 {res}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::StrSlice, [s_id, start_id, end_id]) => {
                let cstr = self.extract_cstr(graph, *s_id, span)?;
                let start = self.load_temp(graph, *start_id, span)?;
                let end = self.load_temp(graph, *end_id, span)?;
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_str_slice(ptr %t{target}, ptr {cstr}, i32 {start}, i32 {end})"
                );
                self.emit_drop_value(&format!("%t{s_id}"), PrimitiveType::String);
                Ok(())
            }
            (BuiltinFunction::StrConcat, [a_id, b_id]) => {
                let ca = self.extract_cstr(graph, *a_id, span)?;
                let cb = self.extract_cstr(graph, *b_id, span)?;
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_str_concat(ptr %t{target}, ptr {ca}, ptr {cb})"
                );
                self.emit_drop_value(&format!("%t{a_id}"), PrimitiveType::String);
                self.emit_drop_value(&format!("%t{b_id}"), PrimitiveType::String);
                Ok(())
            }
            (BuiltinFunction::IntToStr, [val_id]) => {
                let val = self.load_temp(graph, *val_id, span)?;
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_int_to_str(ptr %t{target}, i32 {val})"
                );
                Ok(())
            }
            (BuiltinFunction::ArgCount, []) => {
                let res = self.next_value();
                let _ = writeln!(self.body, "  {res} = call i32 @hpl_arg_count()");
                let _ = writeln!(self.body, "  store i32 {res}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::ArgGet, [idx_id]) => {
                let idx = self.load_temp(graph, *idx_id, span)?;
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_arg_get(ptr %t{target}, i32 {idx})"
                );
                Ok(())
            }
            (BuiltinFunction::FileExists, [p_id]) => {
                let cstr = self.extract_cstr(graph, *p_id, span)?;
                let raw = self.next_value();
                let flag = self.next_value();
                let _ = writeln!(self.body, "  {raw} = call i32 @hpl_file_exists(ptr {cstr})");
                self.emit_drop_value(&format!("%t{p_id}"), PrimitiveType::String);
                let _ = writeln!(self.body, "  {flag} = icmp ne i32 {raw}, 0");
                let _ = writeln!(self.body, "  store i1 {flag}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::FileRead, [p_id]) => {
                let cstr = self.extract_cstr(graph, *p_id, span)?;
                let _ = writeln!(
                    self.body,
                    "  call void @hpl_file_read(ptr %t{target}, ptr {cstr})"
                );
                self.emit_drop_value(&format!("%t{p_id}"), PrimitiveType::String);
                Ok(())
            }
            (BuiltinFunction::FileWrite, [p_id, c_id]) => {
                let cp = self.extract_cstr(graph, *p_id, span)?;
                let cc = self.extract_cstr(graph, *c_id, span)?;
                let raw = self.next_value();
                let flag = self.next_value();
                let _ = writeln!(
                    self.body,
                    "  {raw} = call i32 @hpl_file_write(ptr {cp}, ptr {cc})"
                );
                self.emit_drop_value(&format!("%t{p_id}"), PrimitiveType::String);
                self.emit_drop_value(&format!("%t{c_id}"), PrimitiveType::String);
                let _ = writeln!(self.body, "  {flag} = icmp ne i32 {raw}, 0");
                let _ = writeln!(self.body, "  store i1 {flag}, ptr %t{target}");
                Ok(())
            }
            (BuiltinFunction::SysExec, [cmd_id]) => {
                let cstr = self.extract_cstr(graph, *cmd_id, span)?;
                let res = self.next_value();
                let _ = writeln!(self.body, "  {res} = call i32 @hpl_sys_exec(ptr {cstr})");
                self.emit_drop_value(&format!("%t{cmd_id}"), PrimitiveType::String);
                let _ = writeln!(self.body, "  store i32 {res}, ptr %t{target}");
                Ok(())
            }
            _ => Err(create_error(CodegenError::Unsupported, span)),
        }
    }

    // ====== extract_cstr ====== //
    fn extract_cstr(
        &mut self,
        graph: &ControlFlowGraph,
        temp_id: usize,
        span: Span,
    ) -> Result<String, Diagnostic> {
        let val = self.load_temp(graph, temp_id, span)?;
        let cstr = self.next_value();
        let _ = writeln!(self.body, "  {cstr} = extractvalue %hpl.string {val}, 0");
        Ok(cstr)
    }
}

// ====== translate_print_format ====== //
fn translate_print_format(
    format_text: &str,
    graph: &ControlFlowGraph,
    value_args: &[usize],
    span: Span,
) -> Result<String, Diagnostic> {
    let mut output = String::with_capacity(format_text.len() + 8);
    let mut chars = format_text.chars();
    let mut arg_index = 0usize;
    while let Some(ch) = chars.next() {
        if ch != '%' {
            output.push(ch);
            continue;
        }
        match chars.next() {
            Some('%') => output.push_str("%%"),
            Some('s') | Some('c') => {
                arg_index += 1;
                output.push_str("%s");
            }
            Some('f') => {
                arg_index += 1;
                output.push_str("%f");
            }
            Some('d') => {
                let Some(&arg_id) = value_args.get(arg_index) else {
                    return Err(create_error(CodegenError::Unsupported, span));
                };
                arg_index += 1;
                let PrimitiveType::Integer(kind) = graph.temporaries[arg_id] else {
                    return Err(create_error(CodegenError::Unsupported, span));
                };
                if kind.is_signed() {
                    output.push_str("%lld");
                } else {
                    output.push_str("%llu");
                }
            }
            _ => return Err(create_error(CodegenError::Unsupported, span)),
        }
    }
    Ok(output)
}
