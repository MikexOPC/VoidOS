use super::{
    LoweringResult,
    classification::{classify_access, classify_declared_type},
    create_error,
    scopes::BindingDeclaration,
    state::Builder,
};
use crate::diagnostics::LoweringError;
use crate::intermediate_representation::{
    BindingOwner, FieldDefinition, Function, IntermediateProgram, StructDefinition,
};

impl Builder<'_> {
    // ====== lower_program ====== //
    pub fn lower_program(mut self) -> LoweringResult<IntermediateProgram> {
        self.lower_structs()?;
        for &identifier in &self.analysis.program.global_variables {
            self.lower_statements(identifier)?;
        }
        for identifier in 0..self.analysis.program.functions.len() {
            self.lower_function(identifier)?;
        }
        self.output.global_variables = self.analysis.program.global_variables.clone();
        for (identifier, instruction) in self.instructions.into_iter().enumerate() {
            self.output.instructions.push(instruction.ok_or_else(|| {
                create_error(
                    LoweringError::Unsupported,
                    self.analysis.program.statements[identifier].span,
                )
            })?);
        }
        Ok(self.output)
    }

    // ====== lower_structs ====== //
    fn lower_structs(&mut self) -> LoweringResult<()> {
        let analysis = self.analysis;
        for (identifier, declaration) in analysis.program.structs.iter().enumerate() {
            let mut fields = Vec::new();
            for field in &declaration.fields {
                fields.push(FieldDefinition {
                    name: field.name.clone(),
                    value_type: classify_declared_type(
                        &field.declared_type,
                        &self.struct_ids,
                        &self.enum_names,
                        field.span,
                    )?,
                });
            }
            self.output.structs.push(StructDefinition {
                name: declaration.name.clone(),
                fields,
                is_copyable: analysis
                    .copyable_structs
                    .get(identifier)
                    .copied()
                    .unwrap_or(false),
                span: declaration.span,
            });
        }
        Ok(())
    }

    // ====== lower_function ====== //
    fn lower_function(&mut self, identifier: usize) -> LoweringResult<()> {
        let function = &self.analysis.program.functions[identifier];
        self.claim_node(function.span)?;
        self.current_function = Some(identifier);
        self.enter_scope();
        let mut parameters = Vec::new();
        for parameter in &function.parameters {
            parameters.push(self.declare_binding(BindingDeclaration {
                name: &parameter.name,
                declared_type: &parameter.declared_type,
                is_constant: false,
                owner: BindingOwner::Parameter(identifier),
                access: classify_access(parameter.access),
                span: parameter.span,
            })?);
        }
        self.lower_statements(function.body)?;
        self.leave_scope();
        self.output.functions.push(Function {
            name: function.name.clone(),
            parameters,
            result_type: classify_declared_type(
                &function.return_type,
                &self.struct_ids,
                &self.enum_names,
                function.span,
            )?,
            body: function.body,
            is_entry_point: function.is_entry_point,
            span: function.span,
        });
        self.current_function = None;
        Ok(())
    }
}
