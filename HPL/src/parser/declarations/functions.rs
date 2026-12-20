use crate::abstract_syntax_tree::{Function, Parameter, ParameterAccess};
use crate::diagnostics::{Diagnostic, ParserError, Position};
use crate::integer_kind::DEFAULT_INTEGER_KIND;
use crate::parser::state::Parser;

struct FunctionHeader {
    is_entry_point: bool,
    name: String,
    parameters: Vec<Parameter>,
    return_type: String,
    start: Position,
}

impl Parser<'_> {
    // ====== parse_main ====== //
    pub fn parse_main(&mut self) -> Result<(), Diagnostic> {
        let start = self.read_current_span().start;
        self.token_index += 2;
        self.expect_text("(", ParserError::OpeningParenthesis)?;
        self.expect_text(")", ParserError::ClosingParenthesis)?;
        self.finish_function(FunctionHeader {
            name: "main".to_owned(),
            is_entry_point: true,
            parameters: Vec::new(),
            return_type: DEFAULT_INTEGER_KIND.read_name().to_owned(),
            start,
        })
    }

    // ====== parse_function ====== //
    pub fn parse_function(&mut self) -> Result<(), Diagnostic> {
        let start = self.read_current_span().start;
        self.token_index += 1;
        if self.consume_text("void") {
            let name = self.read_identifier()?;
            let parameters = self.parse_parameters()?;
            return self.finish_function(FunctionHeader {
                name,
                is_entry_point: false,
                parameters,
                return_type: "void".to_owned(),
                start,
            });
        }
        let name = self.read_identifier()?;
        let parameters = self.parse_parameters()?;
        self.expect_text(":", ParserError::ReturnType)?;
        let base_return_type = self.read_type_name()?;
        let array_suffix = self.read_array_type_suffix()?;
        let return_type = format!("{base_return_type}{array_suffix}");
        self.finish_function(FunctionHeader {
            name,
            is_entry_point: false,
            parameters,
            return_type,
            start,
        })
    }

    // ====== parse_parameters ====== //
    fn parse_parameters(&mut self) -> Result<Vec<Parameter>, Diagnostic> {
        self.expect_text("(", ParserError::OpeningParenthesis)?;
        let mut parameters = Vec::new();
        if self.consume_text(")") {
            return Ok(parameters);
        }
        loop {
            let start = self.read_current_span().start;
            let access = self.parse_parameter_access();
            let (name, declared_type) = self.read_binding()?;
            parameters.push(Parameter {
                name,
                declared_type,
                access,
                span: self.span_from(start),
            });
            if !self.consume_text(",") {
                break;
            }
        }
        self.expect_text(")", ParserError::ClosingParenthesis)?;
        Ok(parameters)
    }

    // ====== parse_parameter_access ====== //
    fn parse_parameter_access(&mut self) -> ParameterAccess {
        if !self.consume_text("&") {
            return ParameterAccess::Value;
        }
        if self.consume_text("let") {
            return ParameterAccess::Exclusive;
        }
        ParameterAccess::Shared
    }

    // ====== finish_function ====== //
    fn finish_function(&mut self, header: FunctionHeader) -> Result<(), Diagnostic> {
        let body = self.parse_block()?;
        self.ensure_node_budget()?;
        self.program.functions.push(Function {
            is_public: false,
            is_entry_point: header.is_entry_point,
            name: header.name,
            parameters: header.parameters,
            return_type: header.return_type,
            body,
            span: self.span_from(header.start),
        });
        Ok(())
    }
}
