const DEFAULT_MAXIMUM_BLOCKS: usize = 100_000;
const DEFAULT_MAXIMUM_TEMPORARIES: usize = 1_000_000;
const DEFAULT_MAXIMUM_STEPS: usize = 1_000_000;
const DEFAULT_MAXIMUM_ANALYSIS_CELLS: usize = 100_000_000;

#[derive(Clone, Copy, Debug)]
pub struct ControlFlowLimits {
    pub maximum_blocks: usize,
    pub maximum_temporaries: usize,
    pub maximum_steps: usize,
    pub maximum_analysis_cells: usize,
}

impl Default for ControlFlowLimits {
    // ====== default ====== //
    fn default() -> Self {
        Self {
            maximum_blocks: DEFAULT_MAXIMUM_BLOCKS,
            maximum_temporaries: DEFAULT_MAXIMUM_TEMPORARIES,
            maximum_steps: DEFAULT_MAXIMUM_STEPS,
            maximum_analysis_cells: DEFAULT_MAXIMUM_ANALYSIS_CELLS,
        }
    }
}
