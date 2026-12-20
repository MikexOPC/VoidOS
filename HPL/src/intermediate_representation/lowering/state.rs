use super::classification::{StructIndex, index_enums, index_structs};
use super::{LoweringLimits, LoweringResult, create_error};
use crate::diagnostics::{LoweringError, Position, Span};
use crate::intermediate_representation::{
    BindingId, Expression, ExpressionId, FunctionId, Instruction, InstructionKind,
    IntermediateProgram,
};
use crate::semantic_analysis::AnalysisReport;
use std::collections::{BTreeMap, BTreeSet};

pub(super) struct Builder<'analysis> {
    pub analysis: &'analysis AnalysisReport,
    pub output: IntermediateProgram,
    pub instructions: Vec<Option<Instruction>>,
    pub expression_ids: Vec<Option<ExpressionId>>,
    pub function_ids: BTreeMap<&'analysis str, FunctionId>,
    pub struct_ids: StructIndex<'analysis>,
    pub enum_names: BTreeSet<&'analysis str>,
    pub enum_variants: BTreeMap<(&'analysis str, &'analysis str), i128>,
    pub binding_ids: BTreeMap<&'analysis str, Vec<BindingId>>,
    pub scopes: Vec<Vec<&'analysis str>>,
    pub loops: Vec<usize>,
    pub current_function: Option<FunctionId>,
    limits: LoweringLimits,
    node_count: usize,
}

impl<'analysis> Builder<'analysis> {
    // ====== create_builder ====== //
    pub fn create_builder(
        analysis: &'analysis AnalysisReport,
        limits: LoweringLimits,
    ) -> LoweringResult<Self> {
        let node_count = analysis.program.statements.len();
        if node_count > limits.maximum_nodes {
            let span = analysis
                .program
                .statements
                .first()
                .map_or(Span::point(Position::default()), |statement| statement.span);
            return Err(create_error(LoweringError::NodeLimit, span));
        }
        Ok(Self {
            analysis,
            limits,
            node_count,
            output: IntermediateProgram::default(),
            instructions: (0..node_count).map(|_| None).collect(),
            expression_ids: vec![None; analysis.program.expressions.len()],
            function_ids: index_functions(analysis),
            struct_ids: index_structs(analysis),
            enum_names: index_enums(analysis),
            enum_variants: index_enum_variants(analysis),
            binding_ids: BTreeMap::new(),
            scopes: vec![Vec::new()],
            loops: Vec::new(),
            current_function: None,
        })
    }

    // ====== claim_node ====== //
    pub fn claim_node(&mut self, span: Span) -> LoweringResult<()> {
        if self.node_count >= self.limits.maximum_nodes {
            return Err(create_error(LoweringError::NodeLimit, span));
        }
        self.node_count = self
            .node_count
            .checked_add(1)
            .ok_or_else(|| create_error(LoweringError::NodeLimit, span))?;
        Ok(())
    }

    // ====== add_expression ====== //
    pub fn add_expression(
        &mut self,
        source_identifier: usize,
        expression: Expression,
    ) -> LoweringResult<ExpressionId> {
        self.claim_node(expression.span)?;
        let identifier = self.output.expressions.len();
        self.output.expressions.push(expression);
        self.expression_ids[source_identifier] = Some(identifier);
        Ok(identifier)
    }

    // ====== add_synthetic_expression ====== //
    pub fn add_synthetic_expression(
        &mut self,
        expression: Expression,
    ) -> LoweringResult<ExpressionId> {
        self.claim_node(expression.span)?;
        let identifier = self.output.expressions.len();
        self.output.expressions.push(expression);
        Ok(identifier)
    }

    // ====== add_synthetic_instruction ====== //
    pub fn add_synthetic_instruction(
        &mut self,
        kind: InstructionKind,
        span: Span,
    ) -> LoweringResult<usize> {
        self.claim_node(span)?;
        let identifier = self.instructions.len();
        self.instructions.push(Some(Instruction { kind, span }));
        Ok(identifier)
    }

    // ====== read_expression_id ====== //
    pub fn read_expression_id(&self, identifier: usize) -> LoweringResult<ExpressionId> {
        self.expression_ids[identifier].ok_or_else(|| {
            create_error(
                LoweringError::Unsupported,
                self.analysis.program.expressions[identifier].span,
            )
        })
    }

    // ====== store_instruction ====== //
    pub fn store_instruction(&mut self, identifier: usize, kind: InstructionKind) {
        self.instructions[identifier] = Some(Instruction {
            kind,
            span: self.analysis.program.statements[identifier].span,
        });
    }
}

// ====== index_functions ====== //
fn index_functions(analysis: &AnalysisReport) -> BTreeMap<&str, FunctionId> {
    analysis
        .program
        .functions
        .iter()
        .enumerate()
        .map(|(index, function)| (function.name.as_str(), index))
        .collect()
}

// ====== index_enum_variants ====== //
fn index_enum_variants(analysis: &AnalysisReport) -> BTreeMap<(&str, &str), i128> {
    let mut map = BTreeMap::new();
    for declaration in &analysis.program.enums {
        for (index, variant) in declaration.variants.iter().enumerate() {
            map.insert(
                (declaration.name.as_str(), variant.name.as_str()),
                index as i128,
            );
        }
    }
    map
}
