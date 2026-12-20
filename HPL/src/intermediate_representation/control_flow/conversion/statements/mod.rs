mod branches;
mod loops;
use super::{ConversionResult, Converter};
use crate::diagnostics::Span;
use crate::intermediate_representation::control_flow::{
    BlockId, FlowPathStep, StepKind, TemporaryId, Terminator, TerminatorKind,
};
use crate::intermediate_representation::{
    BindingId, ExpressionId, InstructionId, InstructionKind, PathStep,
};

enum Work {
    Statement(InstructionId),
    StartBlock(BlockId),
    JumpIfOpen(BlockId, Span),
    LeaveScope(Span),
    TestCondition(LoopTest),
    ExitLoop,
}

struct LoopTest {
    condition: ExpressionId,
    if_true: BlockId,
    if_false: BlockId,
    span: Span,
}

// ====== declare_step ====== //
fn declare_step(binding: BindingId, source: TemporaryId) -> StepKind {
    StepKind::DeclareBinding { binding, source }
}

// ====== store_step ====== //
fn store_step(binding: BindingId, source: TemporaryId) -> StepKind {
    StepKind::StoreBinding { binding, source }
}

impl Converter<'_> {
    // ====== convert_statements ====== //
    pub(super) fn convert_statements(
        &mut self,
        children: &[InstructionId],
    ) -> ConversionResult<()> {
        let mut work: Vec<Work> = children
            .iter()
            .rev()
            .map(|&identifier| Work::Statement(identifier))
            .collect();
        while let Some(item) = work.pop() {
            self.run_work(item, &mut work)?;
        }
        Ok(())
    }

    // ====== run_work ====== //
    fn run_work(&mut self, item: Work, work: &mut Vec<Work>) -> ConversionResult<()> {
        match item {
            Work::Statement(identifier) if self.is_open() => {
                self.convert_statement(identifier, work)
            }
            Work::Statement(_) => Ok(()),
            Work::StartBlock(block) => {
                self.current = block;
                Ok(())
            }
            Work::JumpIfOpen(block, span) if self.is_open() => self.jump(block, span),
            Work::JumpIfOpen(..) => Ok(()),
            Work::LeaveScope(span) => self.leave_scope(span),
            Work::TestCondition(test) => self.test_condition(test),
            Work::ExitLoop => {
                self.loops.pop();
                Ok(())
            }
        }
    }

    // ====== convert_statement ====== //
    fn convert_statement(
        &mut self,
        identifier: InstructionId,
        work: &mut Vec<Work>,
    ) -> ConversionResult<()> {
        let program = self.program;
        let instruction = &program.instructions[identifier];
        let span = instruction.span;
        match &instruction.kind {
            InstructionKind::Declare {
                binding,
                initializer,
            } => self.convert_binding_write((*binding, *initializer), declare_step, span),
            InstructionKind::Store { binding, value } => {
                self.convert_binding_write((*binding, *value), store_step, span)
            }
            InstructionKind::StoreField {
                binding,
                path,
                value,
            } => {
                let source = self.convert_expression(*value)?;
                let kind = StepKind::StoreField {
                    binding: *binding,
                    path: path.clone(),
                    source,
                };
                self.push_step(kind, span)
            }
            InstructionKind::StorePath {
                binding,
                path,
                value,
            } => {
                let mut flow_path = Vec::with_capacity(path.len());
                for step in path {
                    let converted = match step {
                        PathStep::Field(field) => FlowPathStep::Field(*field),
                        PathStep::Index(index) => {
                            FlowPathStep::Index(self.convert_expression(*index)?)
                        }
                    };
                    flow_path.push(converted);
                }
                let source = self.convert_expression(*value)?;
                let kind = StepKind::StorePath {
                    binding: *binding,
                    path: flow_path,
                    source,
                };
                self.push_step(kind, span)
            }
            InstructionKind::CheckedIncrement(binding) => {
                self.push_step(StepKind::IncrementBinding { binding: *binding }, span)
            }
            InstructionKind::Evaluate(expression) => {
                let source = self.convert_expression(*expression)?;
                self.push_step(StepKind::Discard { source }, span)
            }
            InstructionKind::Return(value) => self.convert_return(*value, span),
            InstructionKind::Block(children) => self.enter_scope(children, span, work),
            _ => self.convert_control_statement(identifier, work),
        }
    }

    // ====== convert_binding_write ====== //
    fn convert_binding_write(
        &mut self,
        write: (BindingId, ExpressionId),
        create_step: fn(BindingId, TemporaryId) -> StepKind,
        span: Span,
    ) -> ConversionResult<()> {
        let (binding, expression) = write;
        let source = self.convert_expression(expression)?;
        self.push_step(create_step(binding, source), span)
    }

    // ====== convert_return ====== //
    fn convert_return(&mut self, value: Option<ExpressionId>, span: Span) -> ConversionResult<()> {
        let operand = value
            .map(|expression| self.convert_expression(expression))
            .transpose()?;
        self.emit_scope_exits(self.scope_depth, span)?;
        let kind = TerminatorKind::Return(operand);
        self.terminate(Terminator { kind, span })
    }

    // ====== enter_scope ====== //
    fn enter_scope(
        &mut self,
        children: &[InstructionId],
        span: Span,
        work: &mut Vec<Work>,
    ) -> ConversionResult<()> {
        self.push_step(StepKind::EnterScope, span)?;
        self.scope_depth += 1;
        work.push(Work::LeaveScope(span));
        work.extend(
            children
                .iter()
                .rev()
                .map(|&identifier| Work::Statement(identifier)),
        );
        Ok(())
    }

    // ====== leave_scope ====== //
    fn leave_scope(&mut self, span: Span) -> ConversionResult<()> {
        if self.is_open() {
            self.push_step(StepKind::LeaveScope, span)?;
        }
        self.scope_depth -= 1;
        Ok(())
    }

    // ====== emit_scope_exits ====== //
    fn emit_scope_exits(&mut self, count: usize, span: Span) -> ConversionResult<()> {
        for _ in 0..count {
            self.push_step(StepKind::LeaveScope, span)?;
        }
        Ok(())
    }
}
