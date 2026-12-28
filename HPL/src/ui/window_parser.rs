use super::style_parser::{
    LayoutDirection, StyleProperties, StyleSheet, StyleWarning, TextAlign, apply_style_property,
    parse_hex_color, parse_px_value,
};
use crate::diagnostics::{Diagnostic, ErrorKind, Position, Span};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum UiNodeKind {
    Container,
    Rectangle,
    Button,
    Text,
    Image,
    TextInput,
    ScrollView,
}

#[derive(Clone, Debug, Default)]
pub struct TextInputSpec {
    pub placeholder: String,
    pub text_color: Option<u32>,
    pub placeholder_color: Option<u32>,
    pub font: Option<String>,
    pub font_size: Option<i32>,
    pub font_weight: Option<i32>,
}

#[derive(Clone, Debug, Default)]
pub struct TextSpec {
    pub text: String,
    pub format_int_expr: Option<String>,
    pub color: u32,
    pub align: Option<TextAlign>,
    pub font: Option<String>,
    pub font_size: Option<i32>,
    pub font_weight: Option<i32>,
}

#[derive(Clone, Debug)]
pub struct UiNode {
    pub kind: UiNodeKind,
    pub id: Option<String>,
    pub inline_style: StyleProperties,
    pub resolved_style: StyleProperties,
    pub hover_style: StyleProperties,
    pub focus_style: StyleProperties,
    pub text_spec: Option<TextSpec>,
    pub input_spec: Option<TextInputSpec>,
    pub on_click_code: Option<String>,
    pub on_change_code: Option<String>,
    pub on_submit_code: Option<String>,
    pub children: Vec<UiNode>,
    pub span: Span,
}

#[derive(Clone, Debug)]
pub struct UiWindow {
    pub title: String,
    pub width: i32,
    pub height: i32,
    pub maximized_size: Option<(i32, i32)>,
    pub on_key_param: Option<String>,
    pub on_key_code: Option<String>,
    pub children: Vec<UiNode>,
    pub start_offset: usize,
    pub end_offset: usize,
}

// ====== find_and_parse_window ====== //
pub fn find_and_parse_window(source: &str) -> Result<Option<UiWindow>, Diagnostic> {
    let Some(start_offset) = find_window_keyword(source) else {
        return Ok(None);
    };
    let mut parser = WindowParser::new(source, start_offset);
    parser.parse_window().map(Some)
}

// ====== find_window_keyword ====== //
fn find_window_keyword(source: &str) -> Option<usize> {
    let bytes = source.as_bytes();
    let mut i = 0usize;
    let mut in_string = false;
    while i < bytes.len() {
        if bytes[i] == b'"' {
            in_string = !in_string;
            i += 1;
            continue;
        }
        if !in_string && source[i..].starts_with("//") {
            while i < bytes.len() && bytes[i] != b'\n' {
                i += 1;
            }
            continue;
        }
        if !in_string && source[i..].starts_with("window") {
            let before_ok =
                i == 0 || !(bytes[i - 1].is_ascii_alphanumeric() || bytes[i - 1] == b'_');
            let after_idx = i + 6;
            let mut cursor = after_idx;
            while cursor < bytes.len() && bytes[cursor].is_ascii_whitespace() {
                cursor += 1;
            }
            if before_ok && cursor < bytes.len() && bytes[cursor] == b'(' {
                return Some(i);
            }
        }
        i += 1;
    }
    None
}

// ====== merge_styles ====== //
pub fn merge_styles(nodes: &mut [UiNode], sheet: &StyleSheet, warnings: &mut Vec<StyleWarning>) {
    for node in nodes {
        let mut resolved = node.inline_style.clone();
        if let Some(id) = &node.id
            && let Some(rule) = sheet.find_rule(id)
        {
            merge_property(
                &mut resolved.width,
                node.inline_style.width,
                rule.properties.width,
                (id, "width", node.span),
                warnings,
            );
            merge_property(
                &mut resolved.height,
                node.inline_style.height,
                rule.properties.height,
                (id, "height", node.span),
                warnings,
            );
            merge_property(
                &mut resolved.background,
                node.inline_style.background,
                rule.properties.background,
                (id, "background", node.span),
                warnings,
            );
            merge_property(
                &mut resolved.border,
                node.inline_style.border,
                rule.properties.border,
                (id, "border", node.span),
                warnings,
            );
            merge_property(
                &mut resolved.border_color,
                node.inline_style.border_color,
                rule.properties.border_color,
                (id, "border_color", node.span),
                warnings,
            );
            merge_property(
                &mut resolved.border_radius,
                node.inline_style.border_radius,
                rule.properties.border_radius,
                (id, "border_radius", node.span),
                warnings,
            );
            merge_property(
                &mut resolved.shadow,
                node.inline_style.shadow,
                rule.properties.shadow,
                (id, "shadow", node.span),
                warnings,
            );
            merge_property(
                &mut resolved.padding,
                node.inline_style.padding,
                rule.properties.padding,
                (id, "padding", node.span),
                warnings,
            );
            merge_property(
                &mut resolved.gap,
                node.inline_style.gap,
                rule.properties.gap,
                (id, "gap", node.span),
                warnings,
            );
            merge_property(
                &mut resolved.direction,
                node.inline_style.direction,
                rule.properties.direction,
                (id, "direction", node.span),
                warnings,
            );
            merge_property(
                &mut resolved.color,
                node.inline_style.color,
                rule.properties.color,
                (id, "color", node.span),
                warnings,
            );
        }
        node.hover_style = node
            .id
            .as_deref()
            .and_then(|id| sheet.find_hover_rule(id))
            .map(|rule| rule.properties.clone())
            .unwrap_or_default();
        node.focus_style = node
            .id
            .as_deref()
            .and_then(|id| sheet.find_focus_rule(id))
            .map(|rule| rule.properties.clone())
            .unwrap_or_default();
        node.resolved_style = resolved;
        merge_styles(&mut node.children, sheet, warnings);
    }
}

// ====== merge_property ====== //
fn merge_property<T: Copy>(
    out: &mut Option<T>,
    inline_val: Option<T>,
    sheet_val: Option<T>,
    info: (&str, &str, Span),
    warnings: &mut Vec<StyleWarning>,
) {
    let (id, prop_name, span) = info;
    match (inline_val, sheet_val) {
        (Some(val), Some(_)) => {
            *out = Some(val);
            warnings.push(StyleWarning {
                message: format!(
                    "avviso[W1401]: proprieta' '{prop_name}' su '{id}' dichiarata sia in .hpl sia in .hpls; prevale il valore inline in .hpl."
                ),
                span,
            });
        }
        (Some(val), None) | (None, Some(val)) => *out = Some(val),
        (None, None) => *out = None,
    }
}

struct WindowParser<'source> {
    source: &'source str,
    offset: usize,
    line: usize,
    column: usize,
}

impl<'source> WindowParser<'source> {
    // ====== new ====== //
    fn new(source: &'source str, start_offset: usize) -> Self {
        let mut line = 1usize;
        let mut column = 1usize;
        for ch in source[..start_offset].chars() {
            if ch == '\n' {
                line += 1;
                column = 1;
            } else {
                column += 1;
            }
        }
        Self {
            source,
            offset: start_offset,
            line,
            column,
        }
    }

    // ====== parse_window ====== //
    fn parse_window(&mut self) -> Result<UiWindow, Diagnostic> {
        let start_offset = self.offset;
        let keyword = self.read_identifier()?;
        if keyword != "window" {
            return Err(self.error_here());
        }
        self.skip_trivia();
        self.expect_char('(')?;
        self.skip_trivia();
        let title = self.read_string_literal()?;
        self.skip_trivia();
        self.expect_char(',')?;
        self.skip_trivia();
        let width = self.read_window_dimension()?;
        self.skip_trivia();
        self.expect_char(',')?;
        self.skip_trivia();
        let height = self.read_window_dimension()?;
        self.skip_trivia();
        let maximized_size = self.parse_maximized_size()?;
        self.expect_char(')')?;
        self.skip_trivia();
        self.expect_char('{')?;
        let mut children = Vec::new();
        let mut on_key_param = None;
        let mut on_key_code = None;
        loop {
            self.skip_trivia();
            if self.consume_char('}') {
                break;
            }
            if self.is_eof() {
                return Err(self.error_here());
            }
            let saved = (self.offset, self.line, self.column);
            let word = self.read_identifier()?;
            self.skip_trivia();
            if word == "on_key" || word == "OnKey" {
                self.expect_char('(')?;
                self.skip_trivia();
                let param = self.read_identifier()?;
                self.skip_trivia();
                self.expect_char(')')?;
                self.skip_trivia();
                self.expect_char('{')?;
                let raw_code = self.read_balanced_block()?;
                on_key_param = Some(param);
                on_key_code = Some(raw_code);
                continue;
            }
            self.offset = saved.0;
            self.line = saved.1;
            self.column = saved.2;
            children.push(self.parse_node()?);
        }
        Ok(UiWindow {
            title,
            width,
            height,
            maximized_size,
            on_key_param,
            on_key_code,
            children,
            start_offset,
            end_offset: self.offset,
        })
    }

    // ====== parse_maximized_size ====== //
    fn parse_maximized_size(&mut self) -> Result<Option<(i32, i32)>, Diagnostic> {
        if !self.consume_char('-') {
            return Ok(None);
        }
        self.expect_char('>')?;
        self.skip_trivia();
        let width = self.read_window_dimension()?;
        self.skip_trivia();
        self.expect_char(',')?;
        self.skip_trivia();
        let height = self.read_window_dimension()?;
        self.skip_trivia();
        Ok(Some((width, height)))
    }

    // ====== read_window_dimension ====== //
    fn read_window_dimension(&mut self) -> Result<i32, Diagnostic> {
        let start = self.position();
        let is_negative = self.consume_char('-');
        let dimension = self.read_integer()?;
        if is_negative || !(1..=4096).contains(&dimension) {
            return Err(Diagnostic::new(
                ErrorKind::UiWindowDimension,
                Span {
                    start,
                    end: self.position(),
                },
            ));
        }
        Ok(dimension)
    }

    // ====== parse_node ====== //
    fn parse_node(&mut self) -> Result<UiNode, Diagnostic> {
        let start = self.position();
        let kind_name = self.read_identifier()?;
        let kind = match kind_name.as_str() {
            "Container" | "Row" | "Column" => UiNodeKind::Container,
            "Rectangle" => UiNodeKind::Rectangle,
            "Button" => UiNodeKind::Button,
            "Text" => UiNodeKind::Text,
            "Image" => UiNodeKind::Image,
            "TextInput" => UiNodeKind::TextInput,
            "ScrollView" => UiNodeKind::ScrollView,
            _ => {
                return Err(Diagnostic::new(
                    ErrorKind::UiComponent,
                    Span {
                        start,
                        end: self.position(),
                    },
                ));
            }
        };
        let mut inline_style = StyleProperties::default();
        if kind_name == "Row" {
            inline_style.direction = Some(LayoutDirection::Row);
        } else if kind_name == "Column" {
            inline_style.direction = Some(LayoutDirection::Column);
        }
        self.skip_trivia();
        let id = if self.peek() == Some('{') {
            None
        } else {
            let name = self.read_identifier()?;
            if kind == UiNodeKind::Text {
                return Err(self.error_here());
            }
            self.skip_trivia();
            Some(name)
        };
        self.expect_char('{')?;
        let mut node = UiNode {
            kind,
            id,
            inline_style,
            resolved_style: StyleProperties::default(),
            hover_style: StyleProperties::default(),
            focus_style: StyleProperties::default(),
            text_spec: (kind == UiNodeKind::Text).then(|| TextSpec {
                text: String::new(),
                format_int_expr: None,
                color: 0xFFFFFF,
                align: Some(TextAlign::Center),
                font: None,
                font_size: None,
                font_weight: None,
            }),
            input_spec: (kind == UiNodeKind::TextInput).then(TextInputSpec::default),
            on_click_code: None,
            on_change_code: None,
            on_submit_code: None,
            children: Vec::new(),
            span: Span {
                start,
                end: self.position(),
            },
        };
        self.parse_node_body(&mut node)?;
        node.span.end = self.position();
        Ok(node)
    }

    // ====== parse_node_body ====== //
    fn parse_node_body(&mut self, node: &mut UiNode) -> Result<(), Diagnostic> {
        loop {
            self.skip_trivia();
            if self.consume_char('}') {
                break;
            }
            if self.is_eof() {
                return Err(self.error_here());
            }
            let saved = (self.offset, self.line, self.column);
            let word = self.read_identifier()?;
            self.skip_trivia();
            if matches!(
                word.as_str(),
                "Container"
                    | "Row"
                    | "Column"
                    | "Rectangle"
                    | "Button"
                    | "Text"
                    | "Image"
                    | "TextInput"
                    | "ScrollView"
            ) && self.peek() != Some(':')
            {
                self.offset = saved.0;
                self.line = saved.1;
                self.column = saved.2;
                node.children.push(self.parse_node()?);
                continue;
            }
            if word == "OnClick" || word == "on_click" {
                self.expect_char('{')?;
                let raw_code = self.read_balanced_block()?;
                node.on_click_code = Some(raw_code);
                continue;
            }
            if word == "OnChange" || word == "on_change" {
                self.expect_char('{')?;
                let raw_code = self.read_balanced_block()?;
                node.on_change_code = Some(raw_code);
                continue;
            }
            if word == "OnSubmit" || word == "on_submit" {
                self.expect_char('{')?;
                let raw_code = self.read_balanced_block()?;
                node.on_submit_code = Some(raw_code);
                continue;
            }
            self.expect_char(':')?;
            self.skip_trivia();
            let raw_val = self.read_until_semicolon()?;
            self.apply_node_property(node, &word, raw_val.trim())?;
        }
        Ok(())
    }

    // ====== apply_node_property ====== //
    fn apply_node_property(
        &self,
        node: &mut UiNode,
        key: &str,
        value: &str,
    ) -> Result<(), Diagnostic> {
        let pos = self.position();
        if node.kind == UiNodeKind::Text {
            let spec = node.text_spec.get_or_insert_with(TextSpec::default);
            match key {
                "text" => {
                    let (literal, arg_expr) = parse_text_value(value, pos)?;
                    spec.text = literal;
                    spec.format_int_expr = arg_expr;
                    return Ok(());
                }
                "text_color" => {
                    spec.color = parse_hex_color(value, pos)?;
                    return Ok(());
                }
                "text_align" => {
                    spec.align = Some(match value {
                        "left" => TextAlign::Left,
                        "center" => TextAlign::Center,
                        "right" => TextAlign::Right,
                        _ => return Err(self.error_here()),
                    });
                    return Ok(());
                }
                "text_font" => {
                    let unquoted = value
                        .strip_prefix('"')
                        .and_then(|s| s.strip_suffix('"'))
                        .ok_or_else(|| self.error_here())?;
                    spec.font = Some(unquoted.to_owned());
                    return Ok(());
                }
                "text_size" => {
                    match value {
                        "regular" => spec.font_weight = Some(400),
                        "semibold" => spec.font_weight = Some(600),
                        "bold" => spec.font_weight = Some(700),
                        _ => spec.font_size = Some(parse_px_value(value, pos)?),
                    }
                    return Ok(());
                }
                "text_weight" => {
                    spec.font_weight = Some(match value {
                        "regular" => 400,
                        "semibold" => 600,
                        "bold" => 700,
                        _ => return Err(self.error_here()),
                    });
                    return Ok(());
                }
                "text_width" => {
                    let _ = parse_px_value(value, pos)?;
                    return Ok(());
                }
                _ => {}
            }
        }
        if node.kind == UiNodeKind::TextInput {
            let spec = node.input_spec.get_or_insert_with(TextInputSpec::default);
            match key {
                "placeholder" => {
                    let unquoted = value
                        .strip_prefix('"')
                        .and_then(|s| s.strip_suffix('"'))
                        .ok_or_else(|| self.error_here())?;
                    spec.placeholder = unquoted.to_owned();
                    return Ok(());
                }
                "text_color" => {
                    spec.text_color = Some(parse_hex_color(value, pos)?);
                    return Ok(());
                }
                "placeholder_color" => {
                    spec.placeholder_color = Some(parse_hex_color(value, pos)?);
                    return Ok(());
                }
                "text_font" => {
                    let unquoted = value
                        .strip_prefix('"')
                        .and_then(|s| s.strip_suffix('"'))
                        .ok_or_else(|| self.error_here())?;
                    spec.font = Some(unquoted.to_owned());
                    return Ok(());
                }
                "text_size" => {
                    spec.font_size = Some(parse_px_value(value, pos)?);
                    return Ok(());
                }
                "text_weight" => {
                    spec.font_weight = Some(match value {
                        "regular" => 400,
                        "semibold" => 600,
                        "bold" => 700,
                        _ => return Err(self.error_here()),
                    });
                    return Ok(());
                }
                _ => {}
            }
        }
        if node.kind == UiNodeKind::Image
            && matches!(
                key,
                "image_path" | "image_width" | "image_height" | "image_align" | "image_radius"
            )
        {
            return Ok(());
        }
        apply_style_property(&mut node.inline_style, key, value, pos)
    }

    // ====== read_balanced_block ====== //
    fn read_balanced_block(&mut self) -> Result<String, Diagnostic> {
        let start = self.offset;
        let mut depth = 1usize;
        let mut in_string = false;
        while let Some(ch) = self.peek() {
            if ch == '"' {
                in_string = !in_string;
                self.advance();
                continue;
            }
            if !in_string {
                if ch == '{' {
                    depth += 1;
                } else if ch == '}' {
                    depth -= 1;
                    if depth == 0 {
                        let content = self.source[start..self.offset].to_owned();
                        self.advance();
                        return Ok(content);
                    }
                }
            }
            self.advance();
        }
        Err(self.error_here())
    }

    // ====== read_string_literal ====== //
    fn read_string_literal(&mut self) -> Result<String, Diagnostic> {
        self.expect_char('"')?;
        let start = self.offset;
        while let Some(ch) = self.peek() {
            if ch == '"' {
                let text = self.source[start..self.offset].to_owned();
                self.advance();
                return Ok(text);
            }
            if ch == '\n' {
                return Err(self.error_here());
            }
            self.advance();
        }
        Err(self.error_here())
    }

    // ====== read_integer ====== //
    fn read_integer(&mut self) -> Result<i32, Diagnostic> {
        let start = self.offset;
        while self.peek().is_some_and(|ch| ch.is_ascii_digit()) {
            self.advance();
        }
        self.source[start..self.offset]
            .parse::<i32>()
            .map_err(|_| self.error_here())
    }

    // ====== read_identifier ====== //
    fn read_identifier(&mut self) -> Result<String, Diagnostic> {
        let start = self.offset;
        while self
            .peek()
            .is_some_and(|ch| ch.is_ascii_alphanumeric() || ch == '_')
        {
            self.advance();
        }
        if self.offset == start {
            return Err(self.error_here());
        }
        Ok(self.source[start..self.offset].to_owned())
    }

    // ====== read_until_semicolon ====== //
    fn read_until_semicolon(&mut self) -> Result<String, Diagnostic> {
        let start = self.offset;
        let mut in_string = false;
        while let Some(ch) = self.peek() {
            if ch == '"' {
                in_string = !in_string;
                self.advance();
                continue;
            }
            if !in_string {
                if ch == ';' {
                    let text = self.source[start..self.offset].to_owned();
                    self.advance();
                    return Ok(text);
                }
                if ch == '{' || ch == '}' {
                    return Err(self.error_here());
                }
            }
            self.advance();
        }
        Err(self.error_here())
    }

    // ====== skip_trivia ====== //
    fn skip_trivia(&mut self) {
        loop {
            while self.peek().is_some_and(|ch| ch.is_whitespace()) {
                self.advance();
            }
            if self.remaining().starts_with("//") {
                while self.peek().is_some_and(|ch| ch != '\n') {
                    self.advance();
                }
                continue;
            }
            break;
        }
    }

    // ====== expect_char ====== //
    fn expect_char(&mut self, expected: char) -> Result<(), Diagnostic> {
        if self.consume_char(expected) {
            Ok(())
        } else {
            Err(self.error_here())
        }
    }

    // ====== consume_char ====== //
    fn consume_char(&mut self, expected: char) -> bool {
        if self.peek() == Some(expected) {
            self.advance();
            true
        } else {
            false
        }
    }

    // ====== peek ====== //
    fn peek(&self) -> Option<char> {
        self.remaining().chars().next()
    }

    // ====== advance ====== //
    fn advance(&mut self) {
        if let Some(ch) = self.peek() {
            self.offset += ch.len_utf8();
            if ch == '\n' {
                self.line += 1;
                self.column = 1;
            } else {
                self.column += 1;
            }
        }
    }

    // ====== remaining ====== //
    fn remaining(&self) -> &'source str {
        &self.source[self.offset..]
    }

    // ====== is_eof ====== //
    fn is_eof(&self) -> bool {
        self.offset >= self.source.len()
    }

    // ====== position ====== //
    fn position(&self) -> Position {
        Position {
            byte_offset: self.offset,
            line_number: self.line,
            column_number: self.column,
        }
    }

    // ====== error_here ====== //
    fn error_here(&self) -> Diagnostic {
        Diagnostic::new(ErrorKind::UnknownCharacter, Span::point(self.position()))
    }
}

// ====== parse_text_value ====== //
fn parse_text_value(value: &str, pos: Position) -> Result<(String, Option<String>), Diagnostic> {
    let rest = value
        .strip_prefix('"')
        .ok_or_else(|| Diagnostic::new(ErrorKind::UnknownCharacter, Span::point(pos)))?;
    let mut end_quote = None;
    let mut escaped = false;
    for (idx, ch) in rest.char_indices() {
        if escaped {
            escaped = false;
            continue;
        }
        if ch == '\\' {
            escaped = true;
            continue;
        }
        if ch == '"' {
            end_quote = Some(idx);
            break;
        }
    }
    let quote_pos =
        end_quote.ok_or_else(|| Diagnostic::new(ErrorKind::UnknownCharacter, Span::point(pos)))?;
    let literal = rest[..quote_pos].to_owned();
    let tail = rest[quote_pos + 1..].trim();
    if tail.is_empty() {
        return Ok((literal, None));
    }
    let expr = tail
        .strip_prefix(',')
        .map(str::trim)
        .filter(|s| !s.is_empty())
        .ok_or_else(|| Diagnostic::new(ErrorKind::UnknownCharacter, Span::point(pos)))?;
    Ok((literal, Some(expr.to_owned())))
}
