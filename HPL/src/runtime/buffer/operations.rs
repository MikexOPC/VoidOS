use super::BufferBudget;
use crate::diagnostics::RuntimeError;
use crate::intermediate_representation::BuiltinFunction;
use crate::runtime::value::Value;

// ====== execute_buffer_operation ====== //
pub(in crate::runtime) fn execute_buffer_operation(
    operation: BuiltinFunction,
    arguments: &[Value],
    budget: (&BufferBudget, usize),
) -> Result<Value, RuntimeError> {
    match (operation, arguments) {
        (BuiltinFunction::BufferNew, [Value::Integer(size)]) => create_buffer(*size, budget),
        (BuiltinFunction::BufferLen, [Value::Buffer(buffer)]) => {
            let length = buffer.read_length().ok_or(RuntimeError::Unsupported)?;
            Ok(Value::Integer(length as i128))
        }
        (BuiltinFunction::BufferGet, [Value::Buffer(buffer), Value::Integer(index)]) => {
            let index = read_index(*index)?;
            match buffer.read_byte(index).ok_or(RuntimeError::Unsupported)? {
                Some(byte) => Ok(Value::Integer(i128::from(byte))),
                None => Err(RuntimeError::BufferIndex),
            }
        }
        (
            BuiltinFunction::BufferSet,
            [
                Value::Buffer(buffer),
                Value::Integer(index),
                Value::Integer(value),
            ],
        ) => write_byte(buffer, (*index, *value)),
        (BuiltinFunction::BufferCopy, [Value::Buffer(buffer)]) => {
            let bytes = buffer.copy_bytes().ok_or(RuntimeError::Unsupported)?;
            allocate_bytes(bytes, budget)
        }
        _ => Err(RuntimeError::Unsupported),
    }
}

// ====== create_buffer ====== //
fn create_buffer(size: i128, budget: (&BufferBudget, usize)) -> Result<Value, RuntimeError> {
    let size = usize::try_from(size).map_err(|_| RuntimeError::BufferSize)?;
    if size > budget.0.remaining_bytes(budget.1) {
        return Err(RuntimeError::BufferSize);
    }
    allocate_bytes(vec![0; size], budget)
}

// ====== allocate_bytes ====== //
fn allocate_bytes(bytes: Vec<u8>, budget: (&BufferBudget, usize)) -> Result<Value, RuntimeError> {
    budget
        .0
        .allocate_buffer(bytes, budget.1)
        .map(Value::Buffer)
        .ok_or(RuntimeError::BufferSize)
}

// ====== read_index ====== //
fn read_index(index: i128) -> Result<usize, RuntimeError> {
    usize::try_from(index).map_err(|_| RuntimeError::BufferIndex)
}

// ====== write_byte ====== //
fn write_byte(buffer: &super::BufferStorage, write: (i128, i128)) -> Result<Value, RuntimeError> {
    let index = read_index(write.0)?;
    let byte = u8::try_from(write.1).map_err(|_| RuntimeError::Unsupported)?;
    match buffer.write_byte(index, byte) {
        Some(true) => Ok(Value::Void),
        Some(false) => Err(RuntimeError::BufferIndex),
        None => Err(RuntimeError::Unsupported),
    }
}
