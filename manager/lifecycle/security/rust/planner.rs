#![cfg_attr(not(test), no_std)]

// ====== lifecycle planner constants ======

pub const LIFECYCLE_MAX_NODES: usize = 32;
pub const LIFECYCLE_NODE_LIMIT: usize = 1024;
pub const LIFECYCLE_EDGE_LIMIT: usize = 4096;
pub const LIFECYCLE_PARENT_NONE: u32 = 0xFFFF_FFFF;

pub const LIFECYCLE_HANDOFF_MAGIC: u32 = 0x4C43_4631; // "LCF1"
pub const LIFECYCLE_HANDOFF_VERSION: u16 = 1;

pub const LIFECYCLE_PROFILE_ORDINARY: u16 = 1;
pub const LIFECYCLE_PROFILE_FAST: u16 = 2;
pub const LIFECYCLE_PROFILE_SAFE: u16 = 3;

pub const LIFECYCLE_FLAG_ESSENTIAL: u32 = 1;
pub const LIFECYCLE_FLAG_PARALLEL: u32 = 2;
pub const LIFECYCLE_FLAG_DEFER_OK: u32 = 4;
pub const LIFECYCLE_FLAG_RECOVERABLE: u32 = 8;
pub const LIFECYCLE_FLAG_BSP_ONLY: u32 = 16;
pub const LIFECYCLE_FLAGS_MASK: u32 =
    LIFECYCLE_FLAG_ESSENTIAL
    | LIFECYCLE_FLAG_PARALLEL
    | LIFECYCLE_FLAG_DEFER_OK
    | LIFECYCLE_FLAG_RECOVERABLE
    | LIFECYCLE_FLAG_BSP_ONLY;

pub const LIFECYCLE_DEP_REQUIRED: u32 = 1;
pub const LIFECYCLE_DEP_OPTIONAL: u32 = 2;
pub const LIFECYCLE_DEP_ANY_OF: u32 = 3;

pub const LIFECYCLE_PLAN_OK: i32 = 0;
pub const LIFECYCLE_PLAN_ERR_INVALID: i32 = -1;
pub const LIFECYCLE_PLAN_ERR_DUP_ID: i32 = -2;
pub const LIFECYCLE_PLAN_ERR_BAD_PARENT: i32 = -3;
pub const LIFECYCLE_PLAN_ERR_WEIGHT_ORDER: i32 = -4;
pub const LIFECYCLE_PLAN_ERR_CYCLE: i32 = -5;
pub const LIFECYCLE_PLAN_ERR_MISSING_DEP: i32 = -6;

const STATE_ACTIVE: u8 = 1;
const STATE_PLACED: u8 = 2;
const STATE_FULL_PLACED: u8 = 4;

// ====== lifecycle ABI structs ======

#[repr(C)]
#[derive(Copy, Clone)]
pub struct LifecycleNodeSpec {
    pub id: u32,
    pub parent_id: u32,
    pub weight: u16,
    pub subweight: u16,
    pub flags: u32,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct LifecycleDepEdge {
    pub from_id: u32,
    pub to_id: u32,
    pub kind: u32,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct LifecycleBootHandoff {
    pub magic: u32,
    pub version: u16,
    pub profile: u16,
    pub max_weight: u16,
    pub flags: u16,
    pub loader_boot_ms: u32,
    pub checksum: u32,
    pub reserved: u32,
}

// ====== handoff_checksum_private ======

fn handoff_checksum_private(h: &LifecycleBootHandoff) -> u32 {
    let mut hash: u32 = 0x811C_9DC5;
    let words: [u32; 4] = [
        h.magic,
        ((h.version as u32) << 16) | (h.profile as u32),
        ((h.max_weight as u32) << 16) | (h.flags as u32),
        h.loader_boot_ms,
    ];
    let mut i = 0usize;
    while i < words.len() {
        let mut w = words[i];
        let mut b = 0usize;
        while b < 4 {
            hash ^= w & 0xFF;
            hash = hash.wrapping_mul(0x0100_0193);
            w >>= 8;
            b += 1;
        }
        i += 1;
    }
    hash
}

// ====== lifecycle_handoff_checksum ======

#[unsafe(no_mangle)]
pub extern "C" fn lifecycle_handoff_checksum(handoff: *const LifecycleBootHandoff) -> u32 {
    if handoff.is_null() {
        return 0;
    }
    let h = unsafe { &*handoff };
    handoff_checksum_private(h)
}

// ====== lifecycle_handoff_validate ======

#[unsafe(no_mangle)]
pub extern "C" fn lifecycle_handoff_validate(handoff: *const LifecycleBootHandoff) -> u32 {
    if handoff.is_null() {
        return 0;
    }
    let h = unsafe { &*handoff };
    if h.magic != LIFECYCLE_HANDOFF_MAGIC ||
        h.version != LIFECYCLE_HANDOFF_VERSION
    {
        return 0;
    }
    if h.profile != LIFECYCLE_PROFILE_ORDINARY &&
        h.profile != LIFECYCLE_PROFILE_FAST &&
        h.profile != LIFECYCLE_PROFILE_SAFE
    {
        return 0;
    }
    if h.max_weight == 0 ||
        h.flags != 0 ||
        h.reserved != 0
    {
        return 0;
    }
    if handoff_checksum_private(h) != h.checksum {
        return 0;
    }
    1
}

// ====== node_key_less_private ======

fn node_key_less_private(a: &LifecycleNodeSpec, b: &LifecycleNodeSpec, fast_mode: bool) -> bool {
    let a_defer = if fast_mode && (a.flags & LIFECYCLE_FLAG_DEFER_OK) != 0 {
        1u8
    } else {
        0u8
    };
    let b_defer = if fast_mode && (b.flags & LIFECYCLE_FLAG_DEFER_OK) != 0 {
        1u8
    } else {
        0u8
    };
    if a_defer != b_defer {
        return a_defer < b_defer;
    }
    if a.weight != b.weight {
        return a.weight < b.weight;
    }
    if a.subweight != b.subweight {
        return a.subweight < b.subweight;
    }
    a.id < b.id
}

// ====== find_node_index_private ======

fn find_node_index_private(specs: &[LifecycleNodeSpec], id: u32) -> Option<usize> {
    let mut i = 0usize;
    while i < specs.len() {
        if let Some(spec) = specs.get(i) {
            if spec.id == id {
                return Some(i);
            }
        }
        i += 1;
    }
    None
}

// ====== dep_kind_valid_private ======

fn dep_kind_valid_private(kind: u32) -> bool {
    kind == LIFECYCLE_DEP_REQUIRED ||
        kind == LIFECYCLE_DEP_OPTIONAL ||
        kind == LIFECYCLE_DEP_ANY_OF
}

// ====== lifecycle_plan_scratch_bytes ======

#[unsafe(no_mangle)]
pub extern "C" fn lifecycle_plan_scratch_bytes(node_count: u32, edge_count: u32) -> u32 {
    let n = node_count as usize;
    let m = edge_count as usize;
    if n == 0 ||
        n > LIFECYCLE_NODE_LIMIT ||
        m > LIFECYCLE_EDGE_LIMIT
    {
        return 0;
    }
    let total_edges = m + n;
    let edges_bytes = total_edges * 12;
    let indeg_bytes = n * 4;
    let state_bytes = n;
    let raw = edges_bytes + indeg_bytes + state_bytes;
    ((raw + 7) & !7) as u32
}

// ====== resolved_edge_get_private ======

fn resolved_edge_get_private(words: &[u32], idx: usize) -> Option<(usize, usize, u32)> {
    let base = idx * 3;
    let from = *words.get(base)? as usize;
    let to = *words.get(base + 1)? as usize;
    let kind = *words.get(base + 2)?;
    Some((from, to, kind))
}

// ====== resolved_edge_push_private ======

fn resolved_edge_push_private(
    words: &mut [u32],
    resolved_count: &mut usize,
    from_idx: usize,
    to_idx: usize,
    kind: u32,
) -> i32 {
    let mut k = 0usize;
    while k < *resolved_count {
        if let Some((f, t, _)) = resolved_edge_get_private(words, k) {
            if f == from_idx && t == to_idx {
                return LIFECYCLE_PLAN_ERR_INVALID;
            }
        }
        k += 1;
    }
    let base = (*resolved_count) * 3;
    let Some(s0) = words.get_mut(base) else {
        return LIFECYCLE_PLAN_ERR_INVALID;
    };
    *s0 = from_idx as u32;
    let Some(s1) = words.get_mut(base + 1) else {
        return LIFECYCLE_PLAN_ERR_INVALID;
    };
    *s1 = to_idx as u32;
    let Some(s2) = words.get_mut(base + 2) else {
        return LIFECYCLE_PLAN_ERR_INVALID;
    };
    *s2 = kind;
    *resolved_count += 1;
    LIFECYCLE_PLAN_OK
}

// ====== lifecycle_plan_build_dag ======

#[unsafe(no_mangle)]
pub extern "C" fn lifecycle_plan_build_dag(
    specs_ptr: *const LifecycleNodeSpec,
    count: u32,
    edges_ptr: *const LifecycleDepEdge,
    edge_count: u32,
    profile: u16,
    max_weight: u16,
    scratch_ptr: *mut u8,
    scratch_bytes: u32,
    startup_out: *mut u32,
    startup_count_out: *mut u32,
    shutdown_out: *mut u32,
    shutdown_count_out: *mut u32,
) -> i32 {
    if specs_ptr.is_null() ||
        scratch_ptr.is_null() ||
        startup_out.is_null() ||
        startup_count_out.is_null() ||
        shutdown_out.is_null() ||
        shutdown_count_out.is_null() ||
        (edge_count > 0 && edges_ptr.is_null())
    {
        return LIFECYCLE_PLAN_ERR_INVALID;
    }

    let n = count as usize;
    let m = edge_count as usize;
    let needed = lifecycle_plan_scratch_bytes(count, edge_count);
    if needed == 0 ||
        scratch_bytes < needed ||
        (scratch_ptr as usize) % 4 != 0 ||
        max_weight == 0
    {
        return LIFECYCLE_PLAN_ERR_INVALID;
    }
    if profile != LIFECYCLE_PROFILE_ORDINARY &&
        profile != LIFECYCLE_PROFILE_FAST &&
        profile != LIFECYCLE_PROFILE_SAFE
    {
        return LIFECYCLE_PLAN_ERR_INVALID;
    }

    let specs = unsafe { core::slice::from_raw_parts(specs_ptr, n) };
    let edges = if m > 0 {
        unsafe { core::slice::from_raw_parts(edges_ptr, m) }
    } else {
        &[]
    };
    let startup = unsafe { core::slice::from_raw_parts_mut(startup_out, n) };
    let shutdown = unsafe { core::slice::from_raw_parts_mut(shutdown_out, n) };

    let total_edge_cap = m + n;
    let edge_words_len = total_edge_cap * 3;
    let edge_words = unsafe { core::slice::from_raw_parts_mut(scratch_ptr as *mut u32, edge_words_len) };
    let in_deg = unsafe {
        core::slice::from_raw_parts_mut((scratch_ptr as *mut u32).add(edge_words_len), n)
    };
    let states = unsafe {
        core::slice::from_raw_parts_mut(scratch_ptr.add((edge_words_len + n) * 4), n)
    };

    let mut i = 0usize;
    while i < n {
        if let Some(v) = in_deg.get_mut(i) {
            *v = 0;
        }
        if let Some(s) = states.get_mut(i) {
            *s = 0;
        }
        i += 1;
    }

    // 1. Validate nodes and reject duplicate IDs.
    i = 0;
    while i < n {
        let Some(spec_i) = specs.get(i) else {
            return LIFECYCLE_PLAN_ERR_INVALID;
        };
        if spec_i.id == LIFECYCLE_PARENT_NONE ||
            spec_i.weight == 0 ||
            (spec_i.flags & !LIFECYCLE_FLAGS_MASK) != 0
        {
            return LIFECYCLE_PLAN_ERR_INVALID;
        }
        let mut j = i + 1;
        while j < n {
            if let Some(spec_j) = specs.get(j) {
                if spec_i.id == spec_j.id {
                    return LIFECYCLE_PLAN_ERR_DUP_ID;
                }
            }
            j += 1;
        }
        i += 1;
    }

    // 2. Resolve explicit edges and legacy ParentId edges into scratch.
    let mut resolved_count = 0usize;
    i = 0;
    while i < m {
        let Some(e) = edges.get(i) else {
            return LIFECYCLE_PLAN_ERR_INVALID;
        };
        if !dep_kind_valid_private(e.kind) {
            return LIFECYCLE_PLAN_ERR_INVALID;
        }
        let Some(from_idx) = find_node_index_private(specs, e.from_id) else {
            return LIFECYCLE_PLAN_ERR_BAD_PARENT;
        };
        let Some(to_idx) = find_node_index_private(specs, e.to_id) else {
            return LIFECYCLE_PLAN_ERR_BAD_PARENT;
        };
        if from_idx == to_idx {
            return LIFECYCLE_PLAN_ERR_CYCLE;
        }
        let rc = resolved_edge_push_private(edge_words, &mut resolved_count, from_idx, to_idx, e.kind);
        if rc != LIFECYCLE_PLAN_OK {
            return rc;
        }
        i += 1;
    }

    i = 0;
    while i < n {
        if let Some(spec_i) = specs.get(i) {
            if spec_i.parent_id != LIFECYCLE_PARENT_NONE {
                let Some(p) = find_node_index_private(specs, spec_i.parent_id) else {
                    return LIFECYCLE_PLAN_ERR_BAD_PARENT;
                };
                if p == i {
                    return LIFECYCLE_PLAN_ERR_CYCLE;
                }
                let rc = resolved_edge_push_private(
                    edge_words,
                    &mut resolved_count,
                    i,
                    p,
                    LIFECYCLE_DEP_REQUIRED,
                );
                if rc != LIFECYCLE_PLAN_OK {
                    return rc;
                }
            }
        }
        i += 1;
    }

    // 3. Full-graph cycle detection (Kahn) so cycles never hide in filtered nodes.
    let mut e_idx = 0usize;
    while e_idx < resolved_count {
        if let Some((from_idx, _, _)) = resolved_edge_get_private(edge_words, e_idx) {
            if let Some(deg) = in_deg.get_mut(from_idx) {
                *deg += 1;
            }
        }
        e_idx += 1;
    }
    let mut full_done = 0usize;
    while full_done < n {
        let mut picked = n;
        i = 0;
        while i < n {
            let st = states.get(i).copied().unwrap_or(0);
            let deg = in_deg.get(i).copied().unwrap_or(1);
            if (st & STATE_FULL_PLACED) == 0 && deg == 0 {
                picked = i;
                break;
            }
            i += 1;
        }
        if picked >= n {
            return LIFECYCLE_PLAN_ERR_CYCLE;
        }
        if let Some(st) = states.get_mut(picked) {
            *st |= STATE_FULL_PLACED;
        }
        e_idx = 0;
        while e_idx < resolved_count {
            if let Some((from_idx, to_idx, _)) = resolved_edge_get_private(edge_words, e_idx) {
                if to_idx == picked {
                    if let Some(deg) = in_deg.get_mut(from_idx) {
                        if *deg > 0 {
                            *deg -= 1;
                        }
                    }
                }
            }
            e_idx += 1;
        }
        full_done += 1;
    }

    // 4. Filter active nodes by profile and max_weight.
    let mut active_count = 0usize;
    i = 0;
    while i < n {
        if let Some(spec_i) = specs.get(i) {
            let within_weight = spec_i.weight <= max_weight;
            let allowed_profile = if profile == LIFECYCLE_PROFILE_SAFE {
                (spec_i.flags & LIFECYCLE_FLAG_ESSENTIAL) != 0
            } else {
                true
            };
            if within_weight && allowed_profile {
                if let Some(st) = states.get_mut(i) {
                    *st |= STATE_ACTIVE;
                }
                active_count += 1;
            }
        }
        i += 1;
    }

    // In SAFE mode, retain REQUIRED and ANY_OF providers needed by active essential nodes.
    if profile == LIFECYCLE_PROFILE_SAFE {
        let mut pull_changed = true;
        while pull_changed {
            pull_changed = false;
            e_idx = 0;
            while e_idx < resolved_count {
                if let Some((from_idx, to_idx, kind)) = resolved_edge_get_private(edge_words, e_idx) {
                    let from_active = (states.get(from_idx).copied().unwrap_or(0) & STATE_ACTIVE) != 0;
                    let to_active = (states.get(to_idx).copied().unwrap_or(0) & STATE_ACTIVE) != 0;
                    if from_active &&
                        !to_active &&
                        (kind == LIFECYCLE_DEP_REQUIRED || kind == LIFECYCLE_DEP_ANY_OF)
                    {
                        if let Some(spec_to) = specs.get(to_idx) {
                            if spec_to.weight <= max_weight {
                                if let Some(st) = states.get_mut(to_idx) {
                                    *st |= STATE_ACTIVE;
                                }
                                active_count += 1;
                                pull_changed = true;
                            }
                        }
                    }
                }
                e_idx += 1;
            }
        }
    }

    // 5. Fixed-point dependency satisfaction on active set (REQUIRED and ANY_OF).
    let mut changed = true;
    while changed {
        changed = false;
        i = 0;
        while i < n {
            let is_active = (states.get(i).copied().unwrap_or(0) & STATE_ACTIVE) != 0;
            if is_active {
                let mut missing_req = false;
                let mut has_any = false;
                let mut any_ok = false;
                e_idx = 0;
                while e_idx < resolved_count {
                    if let Some((from_idx, to_idx, kind)) = resolved_edge_get_private(edge_words, e_idx) {
                        if from_idx == i {
                            let target_active = (states.get(to_idx).copied().unwrap_or(0) & STATE_ACTIVE) != 0;
                            if kind == LIFECYCLE_DEP_REQUIRED && !target_active {
                                missing_req = true;
                            }
                            else if kind == LIFECYCLE_DEP_ANY_OF {
                                has_any = true;
                                if target_active {
                                    any_ok = true;
                                }
                            }
                        }
                    }
                    e_idx += 1;
                }
                if missing_req || (has_any && !any_ok) {
                    if let Some(spec_i) = specs.get(i) {
                        if (spec_i.flags & LIFECYCLE_FLAG_ESSENTIAL) != 0 {
                            return LIFECYCLE_PLAN_ERR_MISSING_DEP;
                        }
                    }
                    if let Some(st) = states.get_mut(i) {
                        *st &= !STATE_ACTIVE;
                    }
                    active_count -= 1;
                    changed = true;
                }
            }
            i += 1;
        }
    }

    // 6. Deterministic topological sort on active subgraph (dependencies before priority).
    i = 0;
    while i < n {
        if let Some(deg) = in_deg.get_mut(i) {
            *deg = 0;
        }
        i += 1;
    }
    e_idx = 0;
    while e_idx < resolved_count {
        if let Some((from_idx, to_idx, _)) = resolved_edge_get_private(edge_words, e_idx) {
            let from_active = (states.get(from_idx).copied().unwrap_or(0) & STATE_ACTIVE) != 0;
            let to_active = (states.get(to_idx).copied().unwrap_or(0) & STATE_ACTIVE) != 0;
            if from_active && to_active {
                if let Some(deg) = in_deg.get_mut(from_idx) {
                    *deg += 1;
                }
            }
        }
        e_idx += 1;
    }

    let fast_mode = profile == LIFECYCLE_PROFILE_FAST;
    let mut out_len = 0usize;
    while out_len < active_count {
        let mut best = n;
        i = 0;
        while i < n {
            let st = states.get(i).copied().unwrap_or(0);
            let deg = in_deg.get(i).copied().unwrap_or(1);
            if (st & STATE_ACTIVE) != 0 &&
                (st & STATE_PLACED) == 0 &&
                deg == 0
            {
                if let Some(spec_i) = specs.get(i) {
                    let take = match specs.get(best) {
                        None => true,
                        Some(spec_b) => node_key_less_private(spec_i, spec_b, fast_mode),
                    };
                    if take {
                        best = i;
                    }
                }
            }
            i += 1;
        }
        if best >= n {
            return LIFECYCLE_PLAN_ERR_CYCLE;
        }
        if let Some(st) = states.get_mut(best) {
            *st |= STATE_PLACED;
        }
        if let Some(slot) = startup.get_mut(out_len) {
            *slot = best as u32;
        }
        out_len += 1;

        e_idx = 0;
        while e_idx < resolved_count {
            if let Some((from_idx, to_idx, _)) = resolved_edge_get_private(edge_words, e_idx) {
                let from_active = (states.get(from_idx).copied().unwrap_or(0) & STATE_ACTIVE) != 0;
                if from_active && to_idx == best {
                    if let Some(deg) = in_deg.get_mut(from_idx) {
                        if *deg > 0 {
                            *deg -= 1;
                        }
                    }
                }
            }
            e_idx += 1;
        }
    }

    // 7. Shutdown order is the exact reverse of startup order.
    i = 0;
    while i < out_len {
        let rev = out_len - 1 - i;
        if let (Some(&val), Some(slot)) = (startup.get(rev), shutdown.get_mut(i)) {
            *slot = val;
        }
        i += 1;
    }

    unsafe {
        *startup_count_out = out_len as u32;
        *shutdown_count_out = out_len as u32;
    }
    LIFECYCLE_PLAN_OK
}

// ====== lifecycle_plan_metrics ======

#[unsafe(no_mangle)]
pub extern "C" fn lifecycle_plan_metrics(
    specs_ptr: *const LifecycleNodeSpec,
    count: u32,
    edges_ptr: *const LifecycleDepEdge,
    edge_count: u32,
    startup_ptr: *const u32,
    startup_count: u32,
    scratch_ptr: *mut u8,
    scratch_bytes: u32,
    wave_count_out: *mut u32,
    critical_depth_out: *mut u32,
) -> i32 {
    if specs_ptr.is_null() ||
        startup_ptr.is_null() ||
        scratch_ptr.is_null() ||
        wave_count_out.is_null() ||
        critical_depth_out.is_null() ||
        (edge_count > 0 && edges_ptr.is_null())
    {
        return LIFECYCLE_PLAN_ERR_INVALID;
    }
    let n = count as usize;
    let m = edge_count as usize;
    let sc = startup_count as usize;
    if n == 0 ||
        n > LIFECYCLE_NODE_LIMIT ||
        m > LIFECYCLE_EDGE_LIMIT ||
        sc > n
    {
        return LIFECYCLE_PLAN_ERR_INVALID;
    }
    if sc == 0 {
        unsafe {
            *wave_count_out = 0;
            *critical_depth_out = 0;
        }
        return LIFECYCLE_PLAN_OK;
    }
    let needed = n * 8;
    if (scratch_bytes as usize) < needed || (scratch_ptr as usize) % 4 != 0 {
        return LIFECYCLE_PLAN_ERR_INVALID;
    }

    let specs = unsafe { core::slice::from_raw_parts(specs_ptr, n) };
    let edges = if m > 0 {
        unsafe { core::slice::from_raw_parts(edges_ptr, m) }
    } else {
        &[]
    };
    let startup = unsafe { core::slice::from_raw_parts(startup_ptr, sc) };
    let words = unsafe { core::slice::from_raw_parts_mut(scratch_ptr as *mut u32, n * 2) };
    let (level, crit) = words.split_at_mut(n);

    let mut i = 0usize;
    while i < n {
        if let Some(v) = level.get_mut(i) {
            *v = 0;
        }
        if let Some(v) = crit.get_mut(i) {
            *v = 0;
        }
        i += 1;
    }

    // Forward pass: earliest parallel wave depth per planned node.
    let mut max_wave = 0u32;
    let mut s = 0usize;
    while s < sc {
        let idx = startup.get(s).copied().unwrap_or(n as u32) as usize;
        if idx >= n {
            return LIFECYCLE_PLAN_ERR_INVALID;
        }
        let mut best_dep = 0u32;
        if let Some(spec) = specs.get(idx) {
            if spec.parent_id != LIFECYCLE_PARENT_NONE {
                if let Some(pidx) = find_node_index_private(specs, spec.parent_id) {
                    let pl = level.get(pidx).copied().unwrap_or(0);
                    if pl > best_dep {
                        best_dep = pl;
                    }
                }
            }
            let mut e = 0usize;
            while e < edges.len() {
                if let Some(edge) = edges.get(e) {
                    if edge.from_id == spec.id {
                        if let Some(tidx) = find_node_index_private(specs, edge.to_id) {
                            let tl = level.get(tidx).copied().unwrap_or(0);
                            if tl > best_dep {
                                best_dep = tl;
                            }
                        }
                    }
                }
                e += 1;
            }
        }
        let my_level = best_dep.saturating_add(1);
        if let Some(slot) = level.get_mut(idx) {
            *slot = my_level;
        }
        if my_level > max_wave {
            max_wave = my_level;
        }
        s += 1;
    }

    // Backward pass: longest downstream critical chain per planned node.
    let mut max_crit = 0u32;
    let mut rev = sc;
    while rev > 0 {
        rev -= 1;
        let idx = startup.get(rev).copied().unwrap_or(n as u32) as usize;
        let my_crit = crit.get(idx).copied().unwrap_or(0).max(1);
        if let Some(slot) = crit.get_mut(idx) {
            *slot = my_crit;
        }
        if my_crit > max_crit {
            max_crit = my_crit;
        }
        if let Some(spec) = specs.get(idx) {
            let prop = my_crit.saturating_add(1);
            if spec.parent_id != LIFECYCLE_PARENT_NONE {
                if let Some(pidx) = find_node_index_private(specs, spec.parent_id) {
                    if level.get(pidx).copied().unwrap_or(0) > 0 {
                        if let Some(pc) = crit.get_mut(pidx) {
                            if prop > *pc {
                                *pc = prop;
                            }
                        }
                    }
                }
            }
            let mut e = 0usize;
            while e < edges.len() {
                if let Some(edge) = edges.get(e) {
                    if edge.from_id == spec.id {
                        if let Some(tidx) = find_node_index_private(specs, edge.to_id) {
                            if level.get(tidx).copied().unwrap_or(0) > 0 {
                                if let Some(tc) = crit.get_mut(tidx) {
                                    if prop > *tc {
                                        *tc = prop;
                                    }
                                }
                            }
                        }
                    }
                }
                e += 1;
            }
        }
    }

    unsafe {
        *wave_count_out = max_wave;
        *critical_depth_out = max_crit;
    }
    LIFECYCLE_PLAN_OK
}

// ====== lifecycle_plan_build ======

#[unsafe(no_mangle)]
pub extern "C" fn lifecycle_plan_build(
    specs_ptr: *const LifecycleNodeSpec,
    count: u32,
    profile: u16,
    max_weight: u16,
    startup_out: *mut u32,
    startup_count_out: *mut u32,
    shutdown_out: *mut u32,
    shutdown_count_out: *mut u32,
) -> i32 {
    if count == 0 ||
        (count as usize) > LIFECYCLE_MAX_NODES
    {
        return LIFECYCLE_PLAN_ERR_INVALID;
    }
    let mut scratch = [0u32; (LIFECYCLE_MAX_NODES * 4 + LIFECYCLE_MAX_NODES) as usize];
    lifecycle_plan_build_dag(
        specs_ptr,
        count,
        core::ptr::null(),
        0,
        profile,
        max_weight,
        scratch.as_mut_ptr() as *mut u8,
        (scratch.len() * 4) as u32,
        startup_out,
        startup_count_out,
        shutdown_out,
        shutdown_count_out,
    )
}

// ====== unit tests ======

#[cfg(test)]
mod tests {
    use super::*;

    fn make_handoff(profile: u16, max_weight: u16, loader_ms: u32) -> LifecycleBootHandoff {
        let mut h = LifecycleBootHandoff {
            magic: LIFECYCLE_HANDOFF_MAGIC,
            version: LIFECYCLE_HANDOFF_VERSION,
            profile,
            max_weight,
            flags: 0,
            loader_boot_ms: loader_ms,
            checksum: 0,
            reserved: 0,
        };
        h.checksum = lifecycle_handoff_checksum(&h);
        h
    }

    #[test]
    fn user_diagram_weights_and_subweights() {
        let specs = [
            LifecycleNodeSpec { id: 10, parent_id: LIFECYCLE_PARENT_NONE, weight: 1, subweight: 0, flags: LIFECYCLE_FLAG_ESSENTIAL },
            LifecycleNodeSpec { id: 20, parent_id: 10, weight: 2, subweight: 0, flags: LIFECYCLE_FLAG_ESSENTIAL },
            LifecycleNodeSpec { id: 31, parent_id: 20, weight: 3, subweight: 1, flags: LIFECYCLE_FLAG_PARALLEL | LIFECYCLE_FLAG_DEFER_OK },
            LifecycleNodeSpec { id: 30, parent_id: 20, weight: 3, subweight: 0, flags: LIFECYCLE_FLAG_ESSENTIAL | LIFECYCLE_FLAG_PARALLEL },
            LifecycleNodeSpec { id: 40, parent_id: 30, weight: 4, subweight: 0, flags: 0 },
        ];
        let mut startup = [0u32; 5];
        let mut shutdown = [0u32; 5];
        let mut s_len = 0u32;
        let mut d_len = 0u32;

        let rc = lifecycle_plan_build(
            specs.as_ptr(), 5, LIFECYCLE_PROFILE_ORDINARY, 4,
            startup.as_mut_ptr(), &mut s_len, shutdown.as_mut_ptr(), &mut d_len,
        );
        assert_eq!(rc, LIFECYCLE_PLAN_OK);
        assert_eq!((s_len, d_len), (5, 5));
        assert_eq!(startup, [0, 1, 3, 2, 4]);
        assert_eq!(shutdown, [4, 2, 3, 1, 0]);

        let rc_fast = lifecycle_plan_build(
            specs.as_ptr(), 5, LIFECYCLE_PROFILE_FAST, 4,
            startup.as_mut_ptr(), &mut s_len, shutdown.as_mut_ptr(), &mut d_len,
        );
        assert_eq!(rc_fast, LIFECYCLE_PLAN_OK);
        assert_eq!(startup, [0, 1, 3, 4, 2]);
        assert_eq!(shutdown, [2, 4, 3, 1, 0]);
    }

    #[test]
    fn dag_supports_any_of_optional_and_dependency_before_priority() {
        // iommu(1) -> {vblk(20), ahci(21)}, vfs(30) ANY_OF {20, 21}, net(31) REQ 1,
        // security(40) REQ 30 + OPT 31, plus high_prio(50, w=1) REQ 40 (priority after dep).
        let specs = [
            LifecycleNodeSpec { id: 1,  parent_id: LIFECYCLE_PARENT_NONE, weight: 1, subweight: 0, flags: LIFECYCLE_FLAG_ESSENTIAL },
            LifecycleNodeSpec { id: 20, parent_id: 1, weight: 2, subweight: 0, flags: LIFECYCLE_FLAG_ESSENTIAL },
            LifecycleNodeSpec { id: 21, parent_id: 1, weight: 2, subweight: 1, flags: 0 },
            LifecycleNodeSpec { id: 30, parent_id: LIFECYCLE_PARENT_NONE, weight: 3, subweight: 0, flags: LIFECYCLE_FLAG_ESSENTIAL },
            LifecycleNodeSpec { id: 31, parent_id: 1, weight: 3, subweight: 1, flags: LIFECYCLE_FLAG_DEFER_OK },
            LifecycleNodeSpec { id: 40, parent_id: LIFECYCLE_PARENT_NONE, weight: 4, subweight: 0, flags: LIFECYCLE_FLAG_ESSENTIAL },
            LifecycleNodeSpec { id: 50, parent_id: LIFECYCLE_PARENT_NONE, weight: 1, subweight: 0, flags: LIFECYCLE_FLAG_ESSENTIAL },
        ];
        let edges = [
            LifecycleDepEdge { from_id: 30, to_id: 20, kind: LIFECYCLE_DEP_ANY_OF },
            LifecycleDepEdge { from_id: 30, to_id: 21, kind: LIFECYCLE_DEP_ANY_OF },
            LifecycleDepEdge { from_id: 40, to_id: 30, kind: LIFECYCLE_DEP_REQUIRED },
            LifecycleDepEdge { from_id: 40, to_id: 31, kind: LIFECYCLE_DEP_OPTIONAL },
            LifecycleDepEdge { from_id: 50, to_id: 40, kind: LIFECYCLE_DEP_REQUIRED },
        ];
        let need = lifecycle_plan_scratch_bytes(specs.len() as u32, edges.len() as u32) as usize;
        let mut scratch = vec![0u32; (need + 3) / 4];
        let mut startup = [0u32; 7];
        let mut shutdown = [0u32; 7];
        let mut s_len = 0u32;
        let mut d_len = 0u32;

        // ORDINARY: 1 -> 20 -> 21 -> 30 -> 31 -> 40 -> 50 (50 has w=1 but waits for 40)
        let rc = lifecycle_plan_build_dag(
            specs.as_ptr(), 7, edges.as_ptr(), 5, LIFECYCLE_PROFILE_ORDINARY, 4,
            scratch.as_mut_ptr() as *mut u8, (scratch.len() * 4) as u32,
            startup.as_mut_ptr(), &mut s_len, shutdown.as_mut_ptr(), &mut d_len,
        );
        assert_eq!(rc, LIFECYCLE_PLAN_OK);
        assert_eq!(s_len, 7);
        assert_eq!(startup, [0, 1, 2, 3, 4, 5, 6]);
        assert_eq!(shutdown, [6, 5, 4, 3, 2, 1, 0]);

        // SAFE: pulls in non-essential ANY_OF provider 21 for essential vfs, while excluding OPTIONAL net (31).
        let rc_safe = lifecycle_plan_build_dag(
            specs.as_ptr(), 7, edges.as_ptr(), 5, LIFECYCLE_PROFILE_SAFE, 4,
            scratch.as_mut_ptr() as *mut u8, (scratch.len() * 4) as u32,
            startup.as_mut_ptr(), &mut s_len, shutdown.as_mut_ptr(), &mut d_len,
        );
        assert_eq!(rc_safe, LIFECYCLE_PLAN_OK);
        assert_eq!(s_len, 6);
        assert_eq!(&startup[..6], &[0, 1, 2, 3, 5, 6]);
    }

    #[test]
    fn dag_rejects_cycles_self_dep_missing_any_of_and_over_32_nodes() {
        // Cycle: 1 -> 2 -> 3 -> 1
        let cyc_specs = [
            LifecycleNodeSpec { id: 1, parent_id: LIFECYCLE_PARENT_NONE, weight: 1, subweight: 0, flags: 0 },
            LifecycleNodeSpec { id: 2, parent_id: LIFECYCLE_PARENT_NONE, weight: 2, subweight: 0, flags: 0 },
            LifecycleNodeSpec { id: 3, parent_id: LIFECYCLE_PARENT_NONE, weight: 3, subweight: 0, flags: 0 },
        ];
        let cyc_edges = [
            LifecycleDepEdge { from_id: 2, to_id: 1, kind: LIFECYCLE_DEP_REQUIRED },
            LifecycleDepEdge { from_id: 3, to_id: 2, kind: LIFECYCLE_DEP_REQUIRED },
            LifecycleDepEdge { from_id: 1, to_id: 3, kind: LIFECYCLE_DEP_OPTIONAL },
        ];
        let need = lifecycle_plan_scratch_bytes(3, 3) as usize;
        let mut scratch = vec![0u32; (need + 3) / 4];
        let mut out1 = [0u32; 3];
        let mut out2 = [0u32; 3];
        let (mut l1, mut l2) = (0u32, 0u32);
        assert_eq!(
            lifecycle_plan_build_dag(
                cyc_specs.as_ptr(), 3, cyc_edges.as_ptr(), 3, LIFECYCLE_PROFILE_SAFE, 4,
                scratch.as_mut_ptr() as *mut u8, (scratch.len() * 4) as u32,
                out1.as_mut_ptr(), &mut l1, out2.as_mut_ptr(), &mut l2,
            ),
            LIFECYCLE_PLAN_ERR_CYCLE
        );

        // Self-dependency
        let self_edge = [LifecycleDepEdge { from_id: 1, to_id: 1, kind: LIFECYCLE_DEP_REQUIRED }];
        assert_eq!(
            lifecycle_plan_build_dag(
                cyc_specs.as_ptr(), 1, self_edge.as_ptr(), 1, LIFECYCLE_PROFILE_ORDINARY, 4,
                scratch.as_mut_ptr() as *mut u8, (scratch.len() * 4) as u32,
                out1.as_mut_ptr(), &mut l1, out2.as_mut_ptr(), &mut l2,
            ),
            LIFECYCLE_PLAN_ERR_CYCLE
        );

        // Dynamic scale: 48 nodes (> old 32-node limit)
        let mut many = Vec::new();
        for idx in 0..48u32 {
            many.push(LifecycleNodeSpec {
                id: idx + 1,
                parent_id: if idx == 0 { LIFECYCLE_PARENT_NONE } else { idx },
                weight: 1,
                subweight: idx as u16,
                flags: LIFECYCLE_FLAG_ESSENTIAL,
            });
        }
        let need48 = lifecycle_plan_scratch_bytes(48, 0) as usize;
        let mut scratch48 = vec![0u32; (need48 + 3) / 4];
        let mut s48 = [0u32; 48];
        let mut d48 = [0u32; 48];
        let rc48 = lifecycle_plan_build_dag(
            many.as_ptr(), 48, core::ptr::null(), 0, LIFECYCLE_PROFILE_ORDINARY, 4,
            scratch48.as_mut_ptr() as *mut u8, (scratch48.len() * 4) as u32,
            s48.as_mut_ptr(), &mut l1, d48.as_mut_ptr(), &mut l2,
        );
        assert_eq!(rc48, LIFECYCLE_PLAN_OK);
        assert_eq!(l1, 48);
        assert_eq!(s48[0], 0);
        assert_eq!(s48[47], 47);
        assert_eq!(d48[0], 47);
        assert_eq!(d48[47], 0);
    }

    #[test]
    fn handoff_checksum_and_tamper_detection() {
        let mut h = make_handoff(LIFECYCLE_PROFILE_FAST, 4, 145);
        assert_eq!(lifecycle_handoff_validate(&h), 1);
        h.profile = LIFECYCLE_PROFILE_SAFE;
        assert_eq!(lifecycle_handoff_validate(&h), 0);
        h = make_handoff(LIFECYCLE_PROFILE_ORDINARY, 4, 90);
        h.reserved = 1;
        assert_eq!(lifecycle_handoff_validate(&h), 0);
    }

    #[test]
    fn dag_wave_and_critical_depth_metrics() {
        let specs = [
            LifecycleNodeSpec { id: 1, parent_id: LIFECYCLE_PARENT_NONE, weight: 1, subweight: 0, flags: LIFECYCLE_FLAG_ESSENTIAL },
            LifecycleNodeSpec { id: 2, parent_id: 1, weight: 2, subweight: 0, flags: LIFECYCLE_FLAG_PARALLEL },
            LifecycleNodeSpec { id: 3, parent_id: 1, weight: 2, subweight: 1, flags: LIFECYCLE_FLAG_PARALLEL },
            LifecycleNodeSpec { id: 4, parent_id: LIFECYCLE_PARENT_NONE, weight: 3, subweight: 0, flags: LIFECYCLE_FLAG_ESSENTIAL },
        ];
        let edges = [
            LifecycleDepEdge { from_id: 4, to_id: 2, kind: LIFECYCLE_DEP_REQUIRED },
            LifecycleDepEdge { from_id: 4, to_id: 3, kind: LIFECYCLE_DEP_REQUIRED },
        ];
        let need = lifecycle_plan_scratch_bytes(4, 2) as usize;
        let mut scratch = vec![0u32; (need + 3) / 4];
        let mut startup = [0u32; 4];
        let mut shutdown = [0u32; 4];
        let mut sc = 0u32;
        let mut dc = 0u32;
        assert_eq!(
            lifecycle_plan_build_dag(
                specs.as_ptr(), 4, edges.as_ptr(), 2, LIFECYCLE_PROFILE_ORDINARY, 4,
                scratch.as_mut_ptr() as *mut u8, (scratch.len() * 4) as u32,
                startup.as_mut_ptr(), &mut sc, shutdown.as_mut_ptr(), &mut dc,
            ),
            LIFECYCLE_PLAN_OK
        );
        let mut waves = 0u32;
        let mut crit = 0u32;
        assert_eq!(
            lifecycle_plan_metrics(
                specs.as_ptr(), 4, edges.as_ptr(), 2, startup.as_ptr(), sc,
                scratch.as_mut_ptr() as *mut u8, (scratch.len() * 4) as u32,
                &mut waves, &mut crit,
            ),
            LIFECYCLE_PLAN_OK
        );
        assert_eq!(waves, 3);
        assert_eq!(crit, 3);
        assert_eq!(
            lifecycle_plan_metrics(
                core::ptr::null(), 4, edges.as_ptr(), 2, startup.as_ptr(), sc,
                scratch.as_mut_ptr() as *mut u8, (scratch.len() * 4) as u32,
                &mut waves, &mut crit,
            ),
            LIFECYCLE_PLAN_ERR_INVALID
        );
    }
}
