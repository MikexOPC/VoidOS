const DEFAULT_STEPS: usize = 1_000_000;
const DEFAULT_CALLS: usize = 128;
const DEFAULT_ITEMS: usize = 100_000;
const DEFAULT_OUTPUT_BYTES: usize = 1024 * 1024;
const DEFAULT_INPUT_LINE_BYTES: usize = 16 * 1024;
const DEFAULT_BUFFER_BYTES: usize = 1024 * 1024;
const DEFAULT_ARRAY_ELEMENTS: usize = 65_536;
const DEFAULT_STRUCT_FIELDS: usize = 65_536;

#[derive(Clone, Copy, Debug)]
pub struct RuntimeLimits {
    pub maximum_steps: usize,
    pub maximum_calls: usize,
    pub maximum_bindings: usize,
    pub maximum_values: usize,
    pub maximum_tasks: usize,
    pub maximum_output_bytes: usize,
    pub maximum_input_line_bytes: usize,
    pub maximum_text_bytes: usize,
    pub maximum_buffer_bytes: usize,
    pub maximum_array_elements: usize,
    pub maximum_struct_fields: usize,
}

impl Default for RuntimeLimits {
    // ====== default ====== //
    fn default() -> Self {
        Self {
            maximum_steps: DEFAULT_STEPS,
            maximum_calls: DEFAULT_CALLS,
            maximum_bindings: DEFAULT_ITEMS,
            maximum_values: DEFAULT_ITEMS,
            maximum_tasks: DEFAULT_ITEMS,
            maximum_output_bytes: DEFAULT_OUTPUT_BYTES,
            maximum_input_line_bytes: DEFAULT_INPUT_LINE_BYTES,
            maximum_text_bytes: DEFAULT_OUTPUT_BYTES,
            maximum_buffer_bytes: DEFAULT_BUFFER_BYTES,
            maximum_array_elements: DEFAULT_ARRAY_ELEMENTS,
            maximum_struct_fields: DEFAULT_STRUCT_FIELDS,
        }
    }
}
