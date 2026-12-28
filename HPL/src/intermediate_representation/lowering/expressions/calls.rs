use super::super::{LoweringResult, create_error, state::Builder};
use crate::diagnostics::{LoweringError, Span};
use crate::integer_kind::{FloatKind, IntegerKind};
use crate::intermediate_representation::{BuiltinFunction, CallTarget};

impl Builder<'_> {
    // ====== resolve_call_target ====== //
    pub fn resolve_call_target(
        &self,
        name: &str,
        arguments: &[usize],
        span: Span,
    ) -> LoweringResult<CallTarget> {
        if let Some(builtin) = read_builtin(name, arguments) {
            return Ok(CallTarget::Builtin(builtin));
        }
        self.function_ids
            .get(name)
            .copied()
            .map(CallTarget::Function)
            .ok_or_else(|| create_error(LoweringError::Unsupported, span))
    }
}

// ====== read_builtin ====== //
fn read_builtin(name: &str, arguments: &[usize]) -> Option<BuiltinFunction> {
    match name {
        "print" => Some(BuiltinFunction::Print),
        "getline" if arguments.is_empty() => Some(BuiltinFunction::ReadLine),
        "getline" => Some(BuiltinFunction::ReadInto),
        "buffer_new" => Some(BuiltinFunction::BufferNew),
        "buffer_len" => Some(BuiltinFunction::BufferLen),
        "buffer_get" => Some(BuiltinFunction::BufferGet),
        "buffer_set" => Some(BuiltinFunction::BufferSet),
        "buffer_copy" => Some(BuiltinFunction::BufferCopy),
        "list_new" => Some(BuiltinFunction::ListNew),
        "list_push" => Some(BuiltinFunction::ListPush),
        "list_pop" => Some(BuiltinFunction::ListPop),
        "list_len" => Some(BuiltinFunction::ListLen),
        "ui_open" => Some(BuiltinFunction::UiOpen),
        "ui_frame" => Some(BuiltinFunction::UiFrame),
        "ui_clear" => Some(BuiltinFunction::UiClear),
        "ui_rect" => Some(BuiltinFunction::UiRect),
        "ui_button" => Some(BuiltinFunction::UiButton),
        "ui_text" => Some(BuiltinFunction::UiText),
        "ui_text_int" => Some(BuiltinFunction::UiTextInt),
        "ui_present" => Some(BuiltinFunction::UiPresent),
        "ui_close" => Some(BuiltinFunction::UiClose),
        "ui_anim_init" => Some(BuiltinFunction::UiAnimInit),
        "ui_maximized_size" => Some(BuiltinFunction::UiMaximizedSize),
        "ui_anim_start" => Some(BuiltinFunction::UiAnimStart),
        "ui_anim_get" => Some(BuiltinFunction::UiAnimGet),
        "ui_width" => Some(BuiltinFunction::UiWidth),
        "ui_height" => Some(BuiltinFunction::UiHeight),
        "ui_shadow" => Some(BuiltinFunction::UiShadow),
        "ui_poll_key" => Some(BuiltinFunction::UiPollKey),
        "ui_text_input" => Some(BuiltinFunction::UiTextInput),
        "ui_input_get" => Some(BuiltinFunction::UiInputGet),
        "ui_input_set" => Some(BuiltinFunction::UiInputSet),
        "ui_input_focused" => Some(BuiltinFunction::UiInputFocused),
        "ui_clip_push" => Some(BuiltinFunction::UiClipPush),
        "ui_clip_pop" => Some(BuiltinFunction::UiClipPop),
        "ui_scroll_begin" => Some(BuiltinFunction::UiScrollBegin),
        "ui_scroll_end" => Some(BuiltinFunction::UiScrollEnd),
        "ui_scroll_get" => Some(BuiltinFunction::UiScrollGet),
        "ui_scroll_set" => Some(BuiltinFunction::UiScrollSet),
        "str_len" => Some(BuiltinFunction::StrLen),
        "str_byte_at" => Some(BuiltinFunction::StrByteAt),
        "str_slice" => Some(BuiltinFunction::StrSlice),
        "str_concat" => Some(BuiltinFunction::StrConcat),
        "int_to_str" => Some(BuiltinFunction::IntToStr),
        "arg_count" => Some(BuiltinFunction::ArgCount),
        "arg_get" => Some(BuiltinFunction::ArgGet),
        "file_exists" => Some(BuiltinFunction::FileExists),
        "file_read" => Some(BuiltinFunction::FileRead),
        "file_write" => Some(BuiltinFunction::FileWrite),
        "sys_exec" => Some(BuiltinFunction::SysExec),
        _ => IntegerKind::read_declared_name(name)
            .map(BuiltinFunction::ConvertInteger)
            .or_else(|| FloatKind::read_declared_name(name).map(BuiltinFunction::ConvertFloat))
            .or_else(|| IntegerKind::read_parser_name(name).map(BuiltinFunction::ParseInteger)),
    }
}
