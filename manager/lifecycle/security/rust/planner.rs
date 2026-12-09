#![cfg_attr(not(test), no_std)]

// ====== lifecycle planner constants ======

pub const LIFECYCLE_MAX_NODES: usize = 32;
pub const LIFECYCLE_PARENT_NONE: u32 = 0xFFFF_FFFF;

pub const LIFECYCLE_HANDOFF_MAGIC: u32 = 0x4C43_4631; // "LCF1"
pub const LIFECYCLE_HANDOFF_VERSION: u16 = 1;

pub const LIFECYCLE_PROFILE_ORDINARY: u16 = 1;
pub const LIFECYCLE_PROFILE_FAST: u16 = 2;
pub const LIFECYCLE_PROFILE_SAFE: u16 = 3;

pub const LIFECYCLE_FLAG_ESSENTIAL: u32 = 1;
pub const LIFECYCLE_FLAG_PARALLEL: u32 = 2;
pub const LIFECYCLE_FLAG_DEFER_OK: u32 = 4;
pub const LIFECYCLE_FLAGS_MASK: u32 =
    LIFECYCLE_FLAG_ESSENTIAL | LIFECYCLE_FLAG_PARALLEL | LIFECYCLE_FLAG_DEFER_OK;

pub const LIFECYCLE_PLAN_OK: i32 = 0;
pub const LIFECYCLE_PLAN_ERR_INVALID: i32 = -1;
pub const LIFECYCLE_PLAN_ERR_DUP_ID: i32 = -2;
pub const LIFECYCLE_PLAN_ERR_BAD_PARENT: i32 = -3;
pub const LIFECYCLE_PLAN_ERR_WEIGHT_ORDER: i32 = -4;
pub const LIFECYCLE_PLAN_ERR_CYCLE: i32 = -5;
pub const LIFECYCLE_PLAN_ERR_MISSING_DEP: i32 = -6;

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
    if h.magic != LIFECYCLE_HANDOFF_MAGIC || h.version != LIFECYCLE_HANDOFF_VERSION {
        return 0;
    }
    if h.profile != LIFECYCLE_PROFILE_ORDINARY
        && h.profile != LIFECYCLE_PROFILE_FAST
        && h.profile != LIFECYCLE_PROFILE_SAFE
    {
        return 0;
    }
    if h.max_weight == 0 || h.flags != 0 || h.reserved != 0 {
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
        if specs[i].id == id {
            return Some(i);
        }
        i += 1;
    }
    None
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
    if specs_ptr.is_null()
        || startup_out.is_null()
        || startup_count_out.is_null()
        || shutdown_out.is_null()
        || shutdown_count_out.is_null()
    {
        return LIFECYCLE_PLAN_ERR_INVALID;
    }
    let n = count as usize;
    if n == 0 || n > LIFECYCLE_MAX_NODES || max_weight == 0 {
        return LIFECYCLE_PLAN_ERR_INVALID;
    }
    if profile != LIFECYCLE_PROFILE_ORDINARY
        && profile != LIFECYCLE_PROFILE_FAST
        && profile != LIFECYCLE_PROFILE_SAFE
    {
        return LIFECYCLE_PLAN_ERR_INVALID;
    }

    let specs = unsafe { core::slice::from_raw_parts(specs_ptr, n) };
    let startup = unsafe { core::slice::from_raw_parts_mut(startup_out, n) };
    let shutdown = unsafe { core::slice::from_raw_parts_mut(shutdown_out, n) };

    let mut parent_idx: [usize; LIFECYCLE_MAX_NODES] = [LIFECYCLE_MAX_NODES; LIFECYCLE_MAX_NODES];

    // Validate IDs, weights, parents, and strict weight/subweight monotonicity.
    let mut i = 0usize;
    while i < n && i < LIFECYCLE_MAX_NODES {
        let Some(spec_i) = specs.get(i) else {
            return LIFECYCLE_PLAN_ERR_INVALID;
        };
        if spec_i.id == LIFECYCLE_PARENT_NONE
            || spec_i.weight == 0
            || (spec_i.flags & !LIFECYCLE_FLAGS_MASK) != 0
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
        if spec_i.parent_id != LIFECYCLE_PARENT_NONE {
            match find_node_index_private(specs, spec_i.parent_id) {
                Some(p) => {
                    if p == i || p >= LIFECYCLE_MAX_NODES {
                        return LIFECYCLE_PLAN_ERR_CYCLE;
                    }
                    let Some(spec_p) = specs.get(p) else {
                        return LIFECYCLE_PLAN_ERR_BAD_PARENT;
                    };
                    let child_key = ((spec_i.weight as u32) << 16) | (spec_i.subweight as u32);
                    let parent_key = ((spec_p.weight as u32) << 16) | (spec_p.subweight as u32);
                    if child_key <= parent_key {
                        return LIFECYCLE_PLAN_ERR_WEIGHT_ORDER;
                    }
                    parent_idx[i] = p;
                }
                None => return LIFECYCLE_PLAN_ERR_BAD_PARENT,
            }
        }
        i += 1;
    }

    // Determine active nodes according to profile and max_weight.
    let mut active: [bool; LIFECYCLE_MAX_NODES] = [false; LIFECYCLE_MAX_NODES];
    let mut active_count = 0usize;
    i = 0;
    while i < n && i < LIFECYCLE_MAX_NODES {
        if let Some(spec_i) = specs.get(i) {
            let within_weight = spec_i.weight <= max_weight;
            let allowed_profile = if profile == LIFECYCLE_PROFILE_SAFE {
                (spec_i.flags & LIFECYCLE_FLAG_ESSENTIAL) != 0
            } else {
                true
            };
            if within_weight && allowed_profile {
                active[i] = true;
                active_count += 1;
            }
        }
        i += 1;
    }

    // Ensure every active node has an active parent (or drop non-essential orphans).
    let mut changed = true;
    while changed {
        changed = false;
        i = 0;
        while i < n && i < LIFECYCLE_MAX_NODES {
            let p = parent_idx[i];
            if active[i] && p < LIFECYCLE_MAX_NODES && !active[p] {
                if let Some(spec_i) = specs.get(i) {
                    if (spec_i.flags & LIFECYCLE_FLAG_ESSENTIAL) != 0 {
                        return LIFECYCLE_PLAN_ERR_MISSING_DEP;
                    }
                }
                active[i] = false;
                active_count -= 1;
                changed = true;
            }
            i += 1;
        }
    }

    // Build deterministic startup order (parents ready first, then (defer_tier, weight, subweight, id)).
    let fast_mode = profile == LIFECYCLE_PROFILE_FAST;
    let mut placed: [bool; LIFECYCLE_MAX_NODES] = [false; LIFECYCLE_MAX_NODES];
    let mut out_len = 0usize;

    while out_len < active_count && out_len < n {
        let mut best: usize = LIFECYCLE_MAX_NODES;
        i = 0;
        while i < n && i < LIFECYCLE_MAX_NODES {
            if active[i] && !placed[i] {
                let p = parent_idx[i];
                let parent_ready = p >= LIFECYCLE_MAX_NODES || placed[p];
                if parent_ready {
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
            }
            i += 1;
        }
        if best >= LIFECYCLE_MAX_NODES {
            return LIFECYCLE_PLAN_ERR_CYCLE;
        }
        placed[best] = true;
        if let Some(slot) = startup.get_mut(out_len) {
            *slot = best as u32;
        }
        out_len += 1;
    }

    // Shutdown order is the exact reverse of the valid topological startup order:
    // every child is guaranteed to appear before its parent.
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
        // 1 -> 2 -> {3.0, 3.1} -> 4 (child of 3.0)
        let specs = [
            LifecycleNodeSpec {
                id: 10,
                parent_id: LIFECYCLE_PARENT_NONE,
                weight: 1,
                subweight: 0,
                flags: LIFECYCLE_FLAG_ESSENTIAL,
            },
            LifecycleNodeSpec {
                id: 20,
                parent_id: 10,
                weight: 2,
                subweight: 0,
                flags: LIFECYCLE_FLAG_ESSENTIAL,
            },
            LifecycleNodeSpec {
                id: 31,
                parent_id: 20,
                weight: 3,
                subweight: 1,
                flags: LIFECYCLE_FLAG_PARALLEL | LIFECYCLE_FLAG_DEFER_OK,
            },
            LifecycleNodeSpec {
                id: 30,
                parent_id: 20,
                weight: 3,
                subweight: 0,
                flags: LIFECYCLE_FLAG_ESSENTIAL | LIFECYCLE_FLAG_PARALLEL,
            },
            LifecycleNodeSpec {
                id: 40,
                parent_id: 30,
                weight: 4,
                subweight: 0,
                flags: 0,
            },
        ];
        let mut startup = [0u32; 5];
        let mut shutdown = [0u32; 5];
        let mut s_len = 0u32;
        let mut d_len = 0u32;

        let rc = lifecycle_plan_build(
            specs.as_ptr(),
            specs.len() as u32,
            LIFECYCLE_PROFILE_ORDINARY,
            4,
            startup.as_mut_ptr(),
            &mut s_len,
            shutdown.as_mut_ptr(),
            &mut d_len,
        );
        assert_eq!(rc, LIFECYCLE_PLAN_OK);
        assert_eq!(s_len, 5);
        assert_eq!(d_len, 5);
        // Expected startup indices: 0(id10,w1) -> 1(id20,w2) -> 3(id30,w3.0) -> 2(id31,w3.1) -> 4(id40,w4)
        assert_eq!(startup, [0, 1, 3, 2, 4]);
        // Expected shutdown: exact reverse
        assert_eq!(shutdown, [4, 2, 3, 1, 0]);

        // In FAST mode, 31 (DEFER_OK) is deferred after 40!
        let rc_fast = lifecycle_plan_build(
            specs.as_ptr(),
            specs.len() as u32,
            LIFECYCLE_PROFILE_FAST,
            4,
            startup.as_mut_ptr(),
            &mut s_len,
            shutdown.as_mut_ptr(),
            &mut d_len,
        );
        assert_eq!(rc_fast, LIFECYCLE_PLAN_OK);
        assert_eq!(startup, [0, 1, 3, 4, 2]);
        assert_eq!(shutdown, [2, 4, 3, 1, 0]);
    }

    #[test]
    fn safe_profile_filters_non_essential() {
        let specs = [
            LifecycleNodeSpec {
                id: 1,
                parent_id: LIFECYCLE_PARENT_NONE,
                weight: 1,
                subweight: 0,
                flags: LIFECYCLE_FLAG_ESSENTIAL,
            },
            LifecycleNodeSpec {
                id: 2,
                parent_id: 1,
                weight: 2,
                subweight: 0,
                flags: 0,
            },
            LifecycleNodeSpec {
                id: 3,
                parent_id: 1,
                weight: 2,
                subweight: 1,
                flags: LIFECYCLE_FLAG_ESSENTIAL,
            },
        ];
        let mut startup = [0u32; 3];
        let mut shutdown = [0u32; 3];
        let mut s_len = 0u32;
        let mut d_len = 0u32;
        let rc = lifecycle_plan_build(
            specs.as_ptr(),
            3,
            LIFECYCLE_PROFILE_SAFE,
            4,
            startup.as_mut_ptr(),
            &mut s_len,
            shutdown.as_mut_ptr(),
            &mut d_len,
        );
        assert_eq!(rc, LIFECYCLE_PLAN_OK);
        assert_eq!(s_len, 2);
        assert_eq!(&startup[..2], &[0, 2]);
        assert_eq!(&shutdown[..2], &[2, 0]);
    }

    #[test]
    fn rejects_weight_inversion_bad_parent_and_duplicates() {
        let bad_weight = [
            LifecycleNodeSpec {
                id: 1,
                parent_id: LIFECYCLE_PARENT_NONE,
                weight: 2,
                subweight: 0,
                flags: LIFECYCLE_FLAG_ESSENTIAL,
            },
            LifecycleNodeSpec {
                id: 2,
                parent_id: 1,
                weight: 2,
                subweight: 0,
                flags: 0,
            },
        ];
        let mut out = [0u32; 2];
        let mut out2 = [0u32; 2];
        let mut l1 = 0u32;
        let mut l2 = 0u32;
        assert_eq!(
            lifecycle_plan_build(
                bad_weight.as_ptr(),
                2,
                LIFECYCLE_PROFILE_ORDINARY,
                4,
                out.as_mut_ptr(),
                &mut l1,
                out2.as_mut_ptr(),
                &mut l2
            ),
            LIFECYCLE_PLAN_ERR_WEIGHT_ORDER
        );

        let bad_parent = [LifecycleNodeSpec {
            id: 1,
            parent_id: 99,
            weight: 1,
            subweight: 0,
            flags: 0,
        }];
        assert_eq!(
            lifecycle_plan_build(
                bad_parent.as_ptr(),
                1,
                LIFECYCLE_PROFILE_ORDINARY,
                4,
                out.as_mut_ptr(),
                &mut l1,
                out2.as_mut_ptr(),
                &mut l2
            ),
            LIFECYCLE_PLAN_ERR_BAD_PARENT
        );

        let dup = [
            LifecycleNodeSpec {
                id: 5,
                parent_id: LIFECYCLE_PARENT_NONE,
                weight: 1,
                subweight: 0,
                flags: 0,
            },
            LifecycleNodeSpec {
                id: 5,
                parent_id: LIFECYCLE_PARENT_NONE,
                weight: 2,
                subweight: 0,
                flags: 0,
            },
        ];
        assert_eq!(
            lifecycle_plan_build(
                dup.as_ptr(),
                2,
                LIFECYCLE_PROFILE_ORDINARY,
                4,
                out.as_mut_ptr(),
                &mut l1,
                out2.as_mut_ptr(),
                &mut l2
            ),
            LIFECYCLE_PLAN_ERR_DUP_ID
        );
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
}
