use crate::diagnostics::OutputError;

#[derive(Debug, PartialEq, Eq)]
pub enum FormatPart {
    Text(String),
    Integer,
    Float,
    Character,
    LiteralText,
}

// ====== decode_char ====== //
pub fn decode_char(raw: &str) -> Result<char, OutputError> {
    let text = raw
        .strip_prefix('\'')
        .and_then(|text| text.strip_suffix('\''))
        .ok_or(OutputError::InvalidEscape)?;
    let mut characters = text.chars();
    let first = characters.next().ok_or(OutputError::InvalidEscape)?;
    let decoded = if first == '\\' {
        match characters.next() {
            Some('n') => '\n',
            Some('\'') => '\'',
            Some('\\') => '\\',
            Some('0') => '\0',
            _ => return Err(OutputError::InvalidEscape),
        }
    } else {
        first
    };
    if characters.next().is_some() {
        return Err(OutputError::InvalidEscape);
    }
    Ok(decoded)
}

// ====== decode_string ====== //
pub fn decode_string(raw: &str) -> Result<String, OutputError> {
    let text = raw
        .strip_prefix('"')
        .and_then(|text| text.strip_suffix('"'))
        .ok_or(OutputError::LiteralFormat)?;
    let mut decoded = String::new();
    let mut characters = text.chars();
    while let Some(character) = characters.next() {
        if character != '\\' {
            decoded.push(character);
            continue;
        }
        let escaped = match characters.next() {
            Some('n') => '\n',
            Some('"') => '"',
            Some('\\') => '\\',
            _ => return Err(OutputError::InvalidEscape),
        };
        decoded.push(escaped);
    }
    Ok(decoded)
}

// ====== parse_format ====== //
pub fn parse_format(raw: &str) -> Result<Vec<FormatPart>, OutputError> {
    let decoded = decode_string(raw)?;
    parse_decoded_format(&decoded)
}

// ====== parse_decoded_format ====== //
pub(crate) fn parse_decoded_format(decoded: &str) -> Result<Vec<FormatPart>, OutputError> {
    let mut characters = decoded.chars();
    let mut parts = Vec::new();
    let mut text = String::new();
    while let Some(character) = characters.next() {
        if character != '%' {
            text.push(character);
            continue;
        }
        match characters.next() {
            Some('%') => text.push('%'),
            Some('d') => {
                flush_text(&mut text, &mut parts);
                parts.push(FormatPart::Integer);
            }
            Some('f') => {
                flush_text(&mut text, &mut parts);
                parts.push(FormatPart::Float);
            }
            Some('c') => {
                flush_text(&mut text, &mut parts);
                parts.push(FormatPart::Character);
            }
            Some('s') => {
                flush_text(&mut text, &mut parts);
                parts.push(FormatPart::LiteralText);
            }
            _ => return Err(OutputError::InvalidFormat),
        }
    }
    flush_text(&mut text, &mut parts);
    Ok(parts)
}

// ====== flush_text ====== //
fn flush_text(text: &mut String, parts: &mut Vec<FormatPart>) {
    if !text.is_empty() {
        parts.push(FormatPart::Text(std::mem::take(text)));
    }
}
