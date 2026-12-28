use crate::diagnostics::{Diagnostic, ErrorKind, Position, Span};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum TextAlign {
    Left,
    Center,
    Right,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum LayoutDirection {
    Column,
    Row,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct StyleProperties {
    pub width: Option<i32>,
    pub height: Option<i32>,
    pub background: Option<u32>,
    pub border: Option<i32>,
    pub border_color: Option<u32>,
    pub border_radius: Option<i32>,
    pub shadow: Option<i32>,
    pub padding: Option<i32>,
    pub gap: Option<i32>,
    pub direction: Option<LayoutDirection>,
    pub color: Option<u32>,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct StyleWarning {
    pub message: String,
    pub span: Span,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct AnimationSpec {
    pub name: String,
    pub duration_ms: i32,
    pub target: StyleProperties,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct StyleRule {
    pub id: String,
    pub properties: StyleProperties,
    pub animations: Vec<AnimationSpec>,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct StyleSheet {
    pub window_background: Option<u32>,
    pub rules: Vec<StyleRule>,
    pub hover_rules: Vec<StyleRule>,
    pub focus_rules: Vec<StyleRule>,
}

impl StyleSheet {
    // ====== find_rule ====== //
    pub fn find_rule(&self, id: &str) -> Option<&StyleRule> {
        self.rules.iter().find(|rule| rule.id == id)
    }

    // ====== find_hover_rule ====== //
    pub fn find_hover_rule(&self, id: &str) -> Option<&StyleRule> {
        self.hover_rules.iter().find(|rule| rule.id == id)
    }

    // ====== find_focus_rule ====== //
    pub fn find_focus_rule(&self, id: &str) -> Option<&StyleRule> {
        self.focus_rules.iter().find(|rule| rule.id == id)
    }
}

// ====== parse_hpls ====== //
pub fn parse_hpls(source: &str) -> Result<StyleSheet, Diagnostic> {
    let mut parser = HplsParser::new(source);
    parser.parse_sheet()
}

struct HplsParser<'source> {
    source: &'source str,
    offset: usize,
    line: usize,
    column: usize,
}

impl<'source> HplsParser<'source> {
    // ====== new ====== //
    fn new(source: &'source str) -> Self {
        Self {
            source,
            offset: 0,
            line: 1,
            column: 1,
        }
    }

    // ====== parse_sheet ====== //
    fn parse_sheet(&mut self) -> Result<StyleSheet, Diagnostic> {
        let mut sheet = StyleSheet::default();
        loop {
            self.skip_trivia();
            if self.is_eof() {
                break;
            }
            if self.consume_char('#') {
                let id = self.read_identifier()?;
                let pseudo = if self.consume_char(':') {
                    let kind = self.read_identifier()?;
                    if kind != "hover" && kind != "focus" {
                        return Err(self.error_here());
                    }
                    Some(kind)
                } else {
                    None
                };
                self.skip_trivia();
                if !self.consume_char('{') {
                    return Err(self.error_here());
                }
                let rule = self.parse_rule_body(id)?;
                match pseudo.as_deref() {
                    Some("hover") => sheet.hover_rules.push(rule),
                    Some("focus") => sheet.focus_rules.push(rule),
                    _ => sheet.rules.push(rule),
                }
                continue;
            }
            let selector = self.read_identifier()?;
            if selector != "window" {
                return Err(self.error_here());
            }
            self.skip_trivia();
            if !self.consume_char('{') {
                return Err(self.error_here());
            }
            let rule = self.parse_rule_body(selector)?;
            if let Some(bg) = rule.properties.background {
                sheet.window_background = Some(bg);
            }
        }
        Ok(sheet)
    }

    // ====== parse_rule_body ====== //
    fn parse_rule_body(&mut self, id: String) -> Result<StyleRule, Diagnostic> {
        let mut rule = StyleRule {
            id,
            properties: StyleProperties::default(),
            animations: Vec::new(),
        };
        loop {
            self.skip_trivia();
            if self.consume_char('}') {
                break;
            }
            if self.is_eof() {
                return Err(self.error_here());
            }
            let key = self.read_identifier()?;
            self.skip_trivia();
            if key == "animation" {
                let anim = self.parse_animation_block()?;
                rule.animations.push(anim);
                continue;
            }
            if !self.consume_char(':') {
                return Err(self.error_here());
            }
            self.skip_trivia();
            let raw_value = self.read_until_semicolon()?;
            apply_style_property(
                &mut rule.properties,
                &key,
                raw_value.trim(),
                self.position(),
            )?;
        }
        Ok(rule)
    }

    // ====== parse_animation_block ====== //
    fn parse_animation_block(&mut self) -> Result<AnimationSpec, Diagnostic> {
        let name = self.read_identifier()?;
        self.skip_trivia();
        if !self.consume_char('{') {
            return Err(self.error_here());
        }
        let mut duration_ms = 250;
        let mut target = StyleProperties::default();
        loop {
            self.skip_trivia();
            if self.consume_char('}') {
                break;
            }
            if self.is_eof() {
                return Err(self.error_here());
            }
            let key = self.read_identifier()?;
            self.skip_trivia();
            if !self.consume_char(':') {
                return Err(self.error_here());
            }
            self.skip_trivia();
            let raw_value = self.read_until_semicolon()?;
            let trimmed = raw_value.trim();
            if key == "duration" {
                duration_ms = parse_ms_value(trimmed, self.position())?;
            } else {
                apply_style_property(&mut target, &key, trimmed, self.position())?;
            }
        }
        Ok(AnimationSpec {
            name,
            duration_ms,
            target,
        })
    }

    // ====== read_identifier ====== //
    fn read_identifier(&mut self) -> Result<String, Diagnostic> {
        let start = self.offset;
        while let Some(ch) = self.peek() {
            if ch.is_ascii_alphanumeric() || ch == '_' {
                self.advance();
            } else {
                break;
            }
        }
        if self.offset == start {
            return Err(self.error_here());
        }
        Ok(self.source[start..self.offset].to_owned())
    }

    // ====== read_until_semicolon ====== //
    fn read_until_semicolon(&mut self) -> Result<String, Diagnostic> {
        let start = self.offset;
        while let Some(ch) = self.peek() {
            if ch == ';' {
                let text = self.source[start..self.offset].to_owned();
                self.advance();
                return Ok(text);
            }
            if ch == '}' || ch == '{' {
                return Err(self.error_here());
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
            if self.remaining().starts_with("/*") {
                self.advance();
                self.advance();
                while !self.is_eof() && !self.remaining().starts_with("*/") {
                    self.advance();
                }
                if self.remaining().starts_with("*/") {
                    self.advance();
                    self.advance();
                }
                continue;
            }
            break;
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

// ====== apply_style_property ====== //
pub fn apply_style_property(
    props: &mut StyleProperties,
    key: &str,
    value: &str,
    pos: Position,
) -> Result<(), Diagnostic> {
    match key {
        "width" => props.width = Some(parse_px_value(value, pos)?),
        "height" => props.height = Some(parse_px_value(value, pos)?),
        "border" => props.border = Some(parse_px_value(value, pos)?),
        "border_radius" => props.border_radius = Some(parse_px_value(value, pos)?),
        "shadow" => props.shadow = Some(parse_px_value(value, pos)?),
        "padding" => props.padding = Some(parse_px_value(value, pos)?),
        "gap" => props.gap = Some(parse_px_value(value, pos)?),
        "direction" => {
            props.direction = Some(match value {
                "row" => LayoutDirection::Row,
                "column" => LayoutDirection::Column,
                _ => {
                    return Err(Diagnostic::new(
                        ErrorKind::UnknownCharacter,
                        Span::point(pos),
                    ));
                }
            });
        }
        "background" => props.background = Some(parse_hex_color(value, pos)?),
        "border_color" => props.border_color = Some(parse_hex_color(value, pos)?),
        "color" | "text_color" => props.color = Some(parse_hex_color(value, pos)?),
        _ => {
            return Err(Diagnostic::new(
                ErrorKind::UnknownCharacter,
                Span::point(pos),
            ));
        }
    }
    Ok(())
}

// ====== parse_px_value ====== //
pub fn parse_px_value(text: &str, pos: Position) -> Result<i32, Diagnostic> {
    let digits = text
        .strip_suffix("px")
        .ok_or_else(|| Diagnostic::new(ErrorKind::UnknownCharacter, Span::point(pos)))?;
    let value = digits
        .parse::<i32>()
        .map_err(|_| Diagnostic::new(ErrorKind::UnknownCharacter, Span::point(pos)))?;
    if value < 0 {
        return Err(Diagnostic::new(
            ErrorKind::UnknownCharacter,
            Span::point(pos),
        ));
    }
    Ok(value)
}

// ====== parse_ms_value ====== //
pub fn parse_ms_value(text: &str, pos: Position) -> Result<i32, Diagnostic> {
    let digits = text
        .strip_suffix("ms")
        .ok_or_else(|| Diagnostic::new(ErrorKind::UnknownCharacter, Span::point(pos)))?;
    let value = digits
        .parse::<i32>()
        .map_err(|_| Diagnostic::new(ErrorKind::UnknownCharacter, Span::point(pos)))?;
    if value < 0 {
        return Err(Diagnostic::new(
            ErrorKind::UnknownCharacter,
            Span::point(pos),
        ));
    }
    Ok(value)
}

// ====== parse_hex_color ====== //
pub fn parse_hex_color(text: &str, pos: Position) -> Result<u32, Diagnostic> {
    let hex = text
        .strip_prefix('#')
        .ok_or_else(|| Diagnostic::new(ErrorKind::UnknownCharacter, Span::point(pos)))?;
    if hex.len() != 6 {
        return Err(Diagnostic::new(
            ErrorKind::UnknownCharacter,
            Span::point(pos),
        ));
    }
    u32::from_str_radix(hex, 16)
        .map_err(|_| Diagnostic::new(ErrorKind::UnknownCharacter, Span::point(pos)))
}
