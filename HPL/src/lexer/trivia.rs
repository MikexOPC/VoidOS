use super::cursor::Cursor;
use crate::diagnostics::ErrorKind;

// ====== skip_trivia ====== //
pub(super) fn skip_trivia(cursor: &mut Cursor<'_>) -> Result<bool, ErrorKind> {
    if cursor
        .peek_character()
        .is_some_and(|character| matches!(character, ' ' | '\t' | '\r' | '\n'))
    {
        cursor.advance_character();
        return Ok(true);
    }
    if cursor.read_remaining().starts_with("//") {
        while cursor
            .peek_character()
            .is_some_and(|character| !matches!(character, '\r' | '\n'))
        {
            cursor.advance_character();
        }
        return Ok(true);
    }
    if cursor.read_remaining().starts_with("/*") {
        return skip_block_comment(cursor).map(|_| true);
    }
    Ok(false)
}

// ====== skip_block_comment ====== //
fn skip_block_comment(cursor: &mut Cursor<'_>) -> Result<(), ErrorKind> {
    cursor.advance_character();
    cursor.advance_character();
    while cursor.peek_character().is_some() {
        if cursor.read_remaining().starts_with("*/") {
            cursor.advance_character();
            cursor.advance_character();
            return Ok(());
        }
        cursor.advance_character();
    }
    Err(ErrorKind::UnclosedComment)
}

// ====== scan_raw_string ====== //
pub(super) fn scan_raw_string(cursor: &mut Cursor<'_>) -> Result<(), ErrorKind> {
    cursor.advance_character();
    while let Some(character) = cursor.peek_character() {
        if matches!(character, '\r' | '\n') {
            break;
        }
        cursor.advance_character();
        if character == '"' {
            return Ok(());
        }
        if character == '\\' {
            if cursor
                .peek_character()
                .is_none_or(|next| matches!(next, '\r' | '\n'))
            {
                break;
            }
            cursor.advance_character();
        }
    }
    Err(ErrorKind::UnclosedString)
}
