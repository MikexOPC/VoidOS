use super::value::Value;
use crate::diagnostics::RuntimeError;
use crate::intermediate_representation::BuiltinFunction;
use std::cell::{Cell, RefCell};
use std::rc::Rc;

#[derive(Debug)]
pub(super) struct ArrayStorage {
    elements: RefCell<Vec<Value>>,
    live_elements: Rc<Cell<usize>>,
}

#[derive(Default)]
pub(super) struct ArrayBudget {
    live_elements: Rc<Cell<usize>>,
}

impl ArrayBudget {
    // ====== allocate_array ====== //
    pub fn allocate_array(&self, elements: Vec<Value>, maximum: usize) -> Option<Rc<ArrayStorage>> {
        let total = self.live_elements.get().checked_add(elements.len())?;
        if total > maximum {
            return None;
        }
        self.live_elements.set(total);
        Some(Rc::new(ArrayStorage {
            elements: RefCell::new(elements),
            live_elements: Rc::clone(&self.live_elements),
        }))
    }
}

impl ArrayStorage {
    // ====== read_element ====== //
    pub fn read_element(&self, index: usize) -> Option<Option<Value>> {
        let elements = self.elements.try_borrow().ok()?;
        Some(elements.get(index).cloned())
    }

    // ====== write_element ====== //
    pub fn write_element(&self, index: usize, value: Value) -> Option<bool> {
        let mut elements = self.elements.try_borrow_mut().ok()?;
        let Some(slot) = elements.get_mut(index) else {
            return Some(false);
        };
        *slot = value;
        Some(true)
    }

    // ====== borrow_elements ====== //
    pub fn borrow_elements(&self) -> Option<Vec<Value>> {
        self.elements.try_borrow().ok().map(|items| items.clone())
    }

    // ====== len ====== //
    pub fn len(&self) -> Option<usize> {
        self.elements.try_borrow().ok().map(|items| items.len())
    }

    // ====== push_element ====== //
    pub fn push_element(&self, value: Value, maximum: usize) -> Option<bool> {
        let mut elements = self.elements.try_borrow_mut().ok()?;
        let total = self.live_elements.get().checked_add(1)?;
        if total > maximum {
            return Some(false);
        }
        self.live_elements.set(total);
        elements.push(value);
        Some(true)
    }

    // ====== pop_element ====== //
    pub fn pop_element(&self) -> Option<Option<Value>> {
        let mut elements = self.elements.try_borrow_mut().ok()?;
        let popped = elements.pop();
        if popped.is_some() {
            self.live_elements
                .set(self.live_elements.get().saturating_sub(1));
        }
        Some(popped)
    }
}

// ====== execute_list_operation ====== //
pub(super) fn execute_list_operation(
    operation: BuiltinFunction,
    arguments: &[Value],
    (budget, maximum): (&ArrayBudget, usize),
) -> Result<Value, RuntimeError> {
    match operation {
        BuiltinFunction::ListNew => {
            let storage = budget
                .allocate_array(Vec::new(), maximum)
                .ok_or(RuntimeError::ArrayLimit)?;
            Ok(Value::List(storage))
        }
        BuiltinFunction::ListLen => {
            let [Value::List(storage)] = arguments else {
                return Err(RuntimeError::Unsupported);
            };
            let length = storage.len().ok_or(RuntimeError::Unsupported)?;
            let as_i32 = i32::try_from(length).map_err(|_| RuntimeError::ArrayLimit)?;
            Ok(Value::Integer(i128::from(as_i32)))
        }
        BuiltinFunction::ListPush => {
            let [Value::List(storage), value] = arguments else {
                return Err(RuntimeError::Unsupported);
            };
            let pushed = storage
                .push_element(value.clone(), maximum)
                .ok_or(RuntimeError::Unsupported)?;
            if !pushed {
                return Err(RuntimeError::ArrayLimit);
            }
            Ok(Value::Void)
        }
        BuiltinFunction::ListPop => {
            let [Value::List(storage)] = arguments else {
                return Err(RuntimeError::Unsupported);
            };
            let popped = storage.pop_element().ok_or(RuntimeError::Unsupported)?;
            popped.ok_or(RuntimeError::ArrayIndex)
        }
        _ => Err(RuntimeError::Unsupported),
    }
}

impl Drop for ArrayStorage {
    // ====== drop ====== //
    fn drop(&mut self) {
        let length = self.elements.get_mut().len();
        self.live_elements
            .set(self.live_elements.get().saturating_sub(length));
    }
}

impl PartialEq for ArrayStorage {
    // ====== eq ====== //
    fn eq(&self, other: &Self) -> bool {
        self.elements.try_borrow().ok().as_deref() == other.elements.try_borrow().ok().as_deref()
    }
}

impl Eq for ArrayStorage {}
