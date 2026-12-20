use super::array::ArrayBudget;
use super::value::Value;
use crate::diagnostics::RuntimeError;
use std::cell::{Cell, RefCell};
use std::rc::Rc;

#[derive(Debug)]
pub(super) struct StructStorage {
    fields: RefCell<Vec<Value>>,
    live_fields: Rc<Cell<usize>>,
}

#[derive(Default)]
pub(super) struct StructBudget {
    live_fields: Rc<Cell<usize>>,
}

impl StructBudget {
    // ====== allocate_struct ====== //
    pub fn allocate_struct(&self, fields: Vec<Value>, maximum: usize) -> Option<Rc<StructStorage>> {
        let total = self.live_fields.get().checked_add(fields.len())?;
        if total > maximum {
            return None;
        }
        self.live_fields.set(total);
        Some(Rc::new(StructStorage {
            fields: RefCell::new(fields),
            live_fields: Rc::clone(&self.live_fields),
        }))
    }
}

impl Drop for StructStorage {
    // ====== drop ====== //
    fn drop(&mut self) {
        let count = self.fields.get_mut().len();
        self.live_fields
            .set(self.live_fields.get().saturating_sub(count));
    }
}

impl PartialEq for StructStorage {
    // ====== eq ====== //
    fn eq(&self, other: &Self) -> bool {
        self.fields.try_borrow().ok().as_deref() == other.fields.try_borrow().ok().as_deref()
    }
}

impl Eq for StructStorage {}

#[derive(Clone, Copy)]
pub(super) enum RuntimePathStep {
    Field(usize),
    Index(i128),
}

// ====== create_struct_value ====== //
pub(super) fn create_struct_value(
    fields: Vec<Value>,
    budget: &StructBudget,
    maximum: usize,
) -> Result<Value, RuntimeError> {
    let storage = budget
        .allocate_struct(fields, maximum)
        .ok_or(RuntimeError::ResourceLimit)?;
    Ok(Value::Struct(storage))
}

// ====== copy_value ====== //
pub(super) fn copy_value(
    value: &Value,
    budgets: (&ArrayBudget, &StructBudget),
    limits: (usize, usize),
) -> Result<Value, RuntimeError> {
    let (array_budget, struct_budget) = budgets;
    let (max_arrays, max_structs) = limits;
    match value {
        Value::Struct(storage) => {
            let fields = storage
                .fields
                .try_borrow()
                .map_err(|_| RuntimeError::Unsupported)?;
            let mut copies = Vec::with_capacity(fields.len());
            for field in fields.iter() {
                copies.push(copy_value(field, budgets, limits)?);
            }
            create_struct_value(copies, struct_budget, max_structs)
        }
        Value::Array(storage) => {
            let items = storage.borrow_elements().ok_or(RuntimeError::Unsupported)?;
            let mut copies = Vec::with_capacity(items.len());
            for item in &items {
                copies.push(copy_value(item, budgets, limits)?);
            }
            let allocated = array_budget
                .allocate_array(copies, max_arrays)
                .ok_or(RuntimeError::ArrayLimit)?;
            Ok(Value::Array(allocated))
        }
        _ => Ok(value.clone()),
    }
}

// ====== read_field_value ====== //
pub(super) fn read_field_value(owner: &Value, index: usize) -> Option<Value> {
    let Value::Struct(storage) = owner else {
        return None;
    };
    storage.fields.try_borrow().ok()?.get(index).cloned()
}

// ====== read_field_path ====== //
pub(super) fn read_field_path(root: &Value, path: &[usize]) -> Option<Value> {
    let mut current = root.clone();
    for &index in path {
        current = read_field_value(&current, index)?;
    }
    Some(current)
}

// ====== write_field_path ====== //
pub(super) fn write_field_path(root: &Value, path: &[usize], value: Value) -> Option<()> {
    let (&last, parents) = path.split_last()?;
    let Value::Struct(storage) = read_field_path(root, parents)? else {
        return None;
    };
    let mut fields = storage.fields.try_borrow_mut().ok()?;
    *fields.get_mut(last)? = value;
    Some(())
}

// ====== read_array_index ====== //
pub(super) fn read_array_index(array: &Value, index: i128) -> Result<Value, RuntimeError> {
    let (Value::Array(storage) | Value::List(storage)) = array else {
        return Err(RuntimeError::Unsupported);
    };
    let position = usize::try_from(index).map_err(|_| RuntimeError::ArrayIndex)?;
    let element = storage
        .read_element(position)
        .ok_or(RuntimeError::Unsupported)?;
    element.ok_or(RuntimeError::ArrayIndex)
}

// ====== write_runtime_path ====== //
pub(super) fn write_runtime_path(
    root: &Value,
    path: &[RuntimePathStep],
    value: Value,
) -> Result<(), RuntimeError> {
    let (&last, parents) = path.split_last().ok_or(RuntimeError::Unsupported)?;
    let mut current = root.clone();
    for &step in parents {
        current = match step {
            RuntimePathStep::Field(field) => {
                read_field_value(&current, field).ok_or(RuntimeError::Unsupported)?
            }
            RuntimePathStep::Index(index) => read_array_index(&current, index)?,
        };
    }
    match last {
        RuntimePathStep::Field(field) => {
            let Value::Struct(storage) = current else {
                return Err(RuntimeError::Unsupported);
            };
            let mut fields = storage
                .fields
                .try_borrow_mut()
                .map_err(|_| RuntimeError::Unsupported)?;
            let slot = fields.get_mut(field).ok_or(RuntimeError::Unsupported)?;
            *slot = value;
            Ok(())
        }
        RuntimePathStep::Index(index) => {
            let (Value::Array(storage) | Value::List(storage)) = current else {
                return Err(RuntimeError::Unsupported);
            };
            let position = usize::try_from(index).map_err(|_| RuntimeError::ArrayIndex)?;
            let wrote = storage
                .write_element(position, value)
                .ok_or(RuntimeError::Unsupported)?;
            if !wrote {
                return Err(RuntimeError::ArrayIndex);
            }
            Ok(())
        }
    }
}
