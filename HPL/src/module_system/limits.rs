use crate::parser::ParseLimits;

const DEFAULT_MAXIMUM_FILES: usize = 128;
const DEFAULT_MAXIMUM_DEPENDENCY_DEPTH: usize = 32;

#[derive(Clone, Copy, Debug)]
pub struct ProjectLimits {
    pub parsing: ParseLimits,
    pub maximum_files: usize,
    pub maximum_depth: usize,
    pub maximum_bytes: usize,
    pub maximum_tokens: usize,
    pub maximum_nodes: usize,
}

impl Default for ProjectLimits {
    // ====== default ====== //
    fn default() -> Self {
        let parsing = ParseLimits::default();
        Self {
            parsing,
            maximum_files: DEFAULT_MAXIMUM_FILES,
            maximum_depth: DEFAULT_MAXIMUM_DEPENDENCY_DEPTH,
            maximum_bytes: parsing.source.maximum_bytes,
            maximum_tokens: parsing.source.maximum_tokens,
            maximum_nodes: parsing.maximum_nodes,
        }
    }
}
