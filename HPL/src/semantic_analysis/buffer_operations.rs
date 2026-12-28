use super::ExpressionType;
use crate::abstract_syntax_tree::ParameterAccess;
use crate::integer_kind::IntegerKind;

pub(super) type OperationParameter = (ParameterAccess, ExpressionType);

pub(super) struct BufferOperation {
    pub name: &'static str,
    pub parameters: &'static [OperationParameter],
    pub result: ExpressionType,
}

const INDEX: OperationParameter = (
    ParameterAccess::Value,
    ExpressionType::Integer(IntegerKind::I32),
);
const COLOR: OperationParameter = (
    ParameterAccess::Value,
    ExpressionType::Integer(IntegerKind::U32),
);
const TEXT: OperationParameter = (ParameterAccess::Value, ExpressionType::String);
const BYTE: OperationParameter = (
    ParameterAccess::Value,
    ExpressionType::Integer(IntegerKind::U8),
);
const SHARED_BUFFER: OperationParameter = (ParameterAccess::Shared, ExpressionType::Buffer);
const EXCLUSIVE_BUFFER: OperationParameter = (ParameterAccess::Exclusive, ExpressionType::Buffer);

const BUFFER_OPERATIONS: &[BufferOperation] = &[
    BufferOperation {
        name: "buffer_new",
        parameters: &[INDEX],
        result: ExpressionType::Buffer,
    },
    BufferOperation {
        name: "buffer_len",
        parameters: &[SHARED_BUFFER],
        result: ExpressionType::Integer(IntegerKind::I32),
    },
    BufferOperation {
        name: "buffer_get",
        parameters: &[SHARED_BUFFER, INDEX],
        result: ExpressionType::Integer(IntegerKind::U8),
    },
    BufferOperation {
        name: "buffer_set",
        parameters: &[EXCLUSIVE_BUFFER, INDEX, BYTE],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "buffer_copy",
        parameters: &[SHARED_BUFFER],
        result: ExpressionType::Buffer,
    },
    BufferOperation {
        name: "ui_open",
        parameters: &[TEXT, INDEX, INDEX],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "ui_frame",
        parameters: &[],
        result: ExpressionType::Boolean,
    },
    BufferOperation {
        name: "ui_clear",
        parameters: &[COLOR],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "ui_rect",
        parameters: &[INDEX, INDEX, INDEX, INDEX, COLOR, INDEX, COLOR, INDEX],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "ui_button",
        parameters: &[
            INDEX, INDEX, INDEX, INDEX, INDEX, COLOR, COLOR, INDEX, COLOR, COLOR, INDEX,
        ],
        result: ExpressionType::Boolean,
    },
    BufferOperation {
        name: "ui_text",
        parameters: &[
            INDEX, INDEX, INDEX, INDEX, TEXT, COLOR, INDEX, TEXT, INDEX, INDEX,
        ],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "ui_text_int",
        parameters: &[
            INDEX, INDEX, INDEX, INDEX, TEXT, INDEX, COLOR, INDEX, TEXT, INDEX, INDEX,
        ],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "ui_present",
        parameters: &[],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "ui_close",
        parameters: &[],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "ui_anim_init",
        parameters: &[INDEX, INDEX],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "ui_maximized_size",
        parameters: &[INDEX, INDEX],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "ui_anim_start",
        parameters: &[INDEX, INDEX, INDEX],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "ui_anim_get",
        parameters: &[INDEX],
        result: ExpressionType::Integer(IntegerKind::I32),
    },
    BufferOperation {
        name: "ui_width",
        parameters: &[],
        result: ExpressionType::Integer(IntegerKind::I32),
    },
    BufferOperation {
        name: "ui_height",
        parameters: &[],
        result: ExpressionType::Integer(IntegerKind::I32),
    },
    BufferOperation {
        name: "ui_shadow",
        parameters: &[INDEX, INDEX, INDEX, INDEX, INDEX, INDEX],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "ui_poll_key",
        parameters: &[],
        result: ExpressionType::Integer(IntegerKind::I32),
    },
    BufferOperation {
        name: "ui_text_input",
        parameters: &[
            INDEX, INDEX, INDEX, INDEX, INDEX, COLOR, COLOR, INDEX, COLOR, COLOR, INDEX, TEXT,
            COLOR, COLOR, TEXT, INDEX, INDEX,
        ],
        result: ExpressionType::Integer(IntegerKind::I32),
    },
    BufferOperation {
        name: "ui_input_get",
        parameters: &[INDEX],
        result: ExpressionType::String,
    },
    BufferOperation {
        name: "ui_input_set",
        parameters: &[INDEX, TEXT],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "ui_input_focused",
        parameters: &[INDEX],
        result: ExpressionType::Boolean,
    },
    BufferOperation {
        name: "ui_clip_push",
        parameters: &[INDEX, INDEX, INDEX, INDEX],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "ui_clip_pop",
        parameters: &[],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "ui_scroll_begin",
        parameters: &[INDEX, INDEX, INDEX, INDEX, INDEX, INDEX],
        result: ExpressionType::Integer(IntegerKind::I32),
    },
    BufferOperation {
        name: "ui_scroll_end",
        parameters: &[INDEX, INDEX, INDEX, INDEX, INDEX, INDEX],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "ui_scroll_get",
        parameters: &[INDEX],
        result: ExpressionType::Integer(IntegerKind::I32),
    },
    BufferOperation {
        name: "ui_scroll_set",
        parameters: &[INDEX, INDEX],
        result: ExpressionType::Void,
    },
    BufferOperation {
        name: "str_len",
        parameters: &[TEXT],
        result: ExpressionType::Integer(IntegerKind::I32),
    },
    BufferOperation {
        name: "str_byte_at",
        parameters: &[TEXT, INDEX],
        result: ExpressionType::Integer(IntegerKind::U8),
    },
    BufferOperation {
        name: "str_slice",
        parameters: &[TEXT, INDEX, INDEX],
        result: ExpressionType::String,
    },
    BufferOperation {
        name: "str_concat",
        parameters: &[TEXT, TEXT],
        result: ExpressionType::String,
    },
    BufferOperation {
        name: "int_to_str",
        parameters: &[INDEX],
        result: ExpressionType::String,
    },
    BufferOperation {
        name: "arg_count",
        parameters: &[],
        result: ExpressionType::Integer(IntegerKind::I32),
    },
    BufferOperation {
        name: "arg_get",
        parameters: &[INDEX],
        result: ExpressionType::String,
    },
    BufferOperation {
        name: "file_exists",
        parameters: &[TEXT],
        result: ExpressionType::Boolean,
    },
    BufferOperation {
        name: "file_read",
        parameters: &[TEXT],
        result: ExpressionType::String,
    },
    BufferOperation {
        name: "file_write",
        parameters: &[TEXT, TEXT],
        result: ExpressionType::Boolean,
    },
    BufferOperation {
        name: "sys_exec",
        parameters: &[TEXT],
        result: ExpressionType::Integer(IntegerKind::I32),
    },
];

// ====== find_buffer_operation ====== //
pub(super) fn find_buffer_operation(name: &str) -> Option<&'static BufferOperation> {
    BUFFER_OPERATIONS
        .iter()
        .find(|operation| operation.name == name)
}
