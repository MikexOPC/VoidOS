#![cfg_attr(not(test), no_std)]

// ====== integrity security policy constants ======

pub const INTEGRITY_STATE_UNKNOWN: u32 = 0;
pub const INTEGRITY_STATE_OK: u32 = 1;
pub const INTEGRITY_STATE_DEGRADED: u32 = 2;
pub const INTEGRITY_STATE_FAILED: u32 = 3;
pub const INTEGRITY_STATE_PERMANENTLY_FAILED: u32 = 4;

pub const INTEGRITY_ACTION_IGNORE: u32 = 0;
pub const INTEGRITY_ACTION_RECOVER: u32 = 1;

pub const INTEGRITY_MAX_BOOT_RETRIES: u32 = 1;
pub const INTEGRITY_MAX_BG_RECOVERS: u32 = 3;
pub const INTEGRITY_RECOVER_COOLDOWN_MS: u64 = 5_000;
pub const INTEGRITY_NOTIFY_COOLDOWN_MS: u64 = 10_000;

// ====== integrity_policy_boot_retry_allowed ======

#[unsafe(no_mangle)]
pub extern "C" fn integrity_policy_boot_retry_allowed(
    recover_attempts: u32,
    has_recover: u32,
) -> u32 {
    if has_recover != 0 && recover_attempts < INTEGRITY_MAX_BOOT_RETRIES {
        1
    } else {
        0
    }
}

// ====== integrity_policy_next_state ======

#[unsafe(no_mangle)]
pub extern "C" fn integrity_policy_next_state(
    prev_state: u32,
    check_result: u32,
    recover_count: u32,
) -> u32 {
    if prev_state == INTEGRITY_STATE_PERMANENTLY_FAILED {
        return INTEGRITY_STATE_PERMANENTLY_FAILED;
    }
    match check_result {
        INTEGRITY_STATE_OK => INTEGRITY_STATE_OK,
        INTEGRITY_STATE_DEGRADED => INTEGRITY_STATE_DEGRADED,
        INTEGRITY_STATE_FAILED => {
            if recover_count >= INTEGRITY_MAX_BG_RECOVERS {
                INTEGRITY_STATE_PERMANENTLY_FAILED
            } else {
                INTEGRITY_STATE_FAILED
            }
        }
        _ => INTEGRITY_STATE_FAILED,
    }
}

// ====== integrity_policy_should_notify ======

#[unsafe(no_mangle)]
pub extern "C" fn integrity_policy_should_notify(
    prev_state: u32,
    next_state: u32,
    now_ms: u64,
    last_notify_ms: u64,
    ignored: u32,
) -> u32 {
    if next_state != INTEGRITY_STATE_DEGRADED
        && next_state != INTEGRITY_STATE_FAILED
        && next_state != INTEGRITY_STATE_PERMANENTLY_FAILED
    {
        return 0;
    }
    if ignored != 0 && next_state <= prev_state {
        return 0;
    }
    if prev_state != next_state {
        return 1;
    }
    let elapsed = now_ms.saturating_sub(last_notify_ms);
    if last_notify_ms == 0 || elapsed >= INTEGRITY_NOTIFY_COOLDOWN_MS {
        1
    } else {
        0
    }
}

// ====== integrity_policy_action_allowed ======

#[unsafe(no_mangle)]
pub extern "C" fn integrity_policy_action_allowed(
    action: u32,
    state: u32,
    has_recover: u32,
    recover_count: u32,
    now_ms: u64,
    last_recover_ms: u64,
) -> u32 {
    match action {
        INTEGRITY_ACTION_IGNORE => {
            if state == INTEGRITY_STATE_DEGRADED
                || state == INTEGRITY_STATE_FAILED
                || state == INTEGRITY_STATE_PERMANENTLY_FAILED
            {
                1
            } else {
                0
            }
        }
        INTEGRITY_ACTION_RECOVER => {
            if has_recover == 0 {
                return 0;
            }
            if state != INTEGRITY_STATE_DEGRADED && state != INTEGRITY_STATE_FAILED {
                return 0;
            }
            if recover_count >= INTEGRITY_MAX_BG_RECOVERS {
                return 0;
            }
            if last_recover_ms != 0
                && now_ms.saturating_sub(last_recover_ms) < INTEGRITY_RECOVER_COOLDOWN_MS
            {
                return 0;
            }
            1
        }
        _ => 0,
    }
}

// ====== unit tests ======

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn boot_retry_anti_loop() {
        assert_eq!(integrity_policy_boot_retry_allowed(0, 1), 1);
        assert_eq!(integrity_policy_boot_retry_allowed(1, 1), 0);
        assert_eq!(integrity_policy_boot_retry_allowed(0, 0), 0);
    }

    #[test]
    fn state_transitions_and_permanent_failure() {
        assert_eq!(
            integrity_policy_next_state(INTEGRITY_STATE_OK, INTEGRITY_STATE_DEGRADED, 0),
            INTEGRITY_STATE_DEGRADED
        );
        assert_eq!(
            integrity_policy_next_state(INTEGRITY_STATE_DEGRADED, INTEGRITY_STATE_FAILED, 3),
            INTEGRITY_STATE_PERMANENTLY_FAILED
        );
        assert_eq!(
            integrity_policy_next_state(INTEGRITY_STATE_PERMANENTLY_FAILED, INTEGRITY_STATE_OK, 3),
            INTEGRITY_STATE_PERMANENTLY_FAILED
        );
    }

    #[test]
    fn notify_cooldown_and_ignore() {
        assert_eq!(
            integrity_policy_should_notify(INTEGRITY_STATE_OK, INTEGRITY_STATE_DEGRADED, 1000, 0, 0),
            1
        );
        // Suppressed when ignored and severity did not worsen.
        assert_eq!(
            integrity_policy_should_notify(INTEGRITY_STATE_DEGRADED, INTEGRITY_STATE_DEGRADED, 20_000, 1000, 1),
            0
        );
        // Escalation from DEGRADED to FAILED re-notifies even if previously ignored.
        assert_eq!(
            integrity_policy_should_notify(INTEGRITY_STATE_DEGRADED, INTEGRITY_STATE_FAILED, 2000, 1000, 1),
            1
        );
        // Same state respects cooldown.
        assert_eq!(
            integrity_policy_should_notify(INTEGRITY_STATE_DEGRADED, INTEGRITY_STATE_DEGRADED, 5000, 1000, 0),
            0
        );
        assert_eq!(
            integrity_policy_should_notify(INTEGRITY_STATE_DEGRADED, INTEGRITY_STATE_DEGRADED, 11_000, 1000, 0),
            1
        );
    }

    #[test]
    fn action_rate_limit_and_caps() {
        // Reject invalid actions or OK state.
        assert_eq!(integrity_policy_action_allowed(99, INTEGRITY_STATE_FAILED, 1, 0, 10_000, 0), 0);
        assert_eq!(integrity_policy_action_allowed(INTEGRITY_ACTION_RECOVER, INTEGRITY_STATE_OK, 1, 0, 10_000, 0), 0);
        // Allow first recover, block within 5s cooldown, allow after 5s.
        assert_eq!(integrity_policy_action_allowed(INTEGRITY_ACTION_RECOVER, INTEGRITY_STATE_DEGRADED, 1, 0, 10_000, 0), 1);
        assert_eq!(integrity_policy_action_allowed(INTEGRITY_ACTION_RECOVER, INTEGRITY_STATE_DEGRADED, 1, 1, 14_000, 10_000), 0);
        assert_eq!(integrity_policy_action_allowed(INTEGRITY_ACTION_RECOVER, INTEGRITY_STATE_DEGRADED, 1, 1, 15_000, 10_000), 1);
        // Block after max recovers.
        assert_eq!(integrity_policy_action_allowed(INTEGRITY_ACTION_RECOVER, INTEGRITY_STATE_FAILED, 1, 3, 50_000, 10_000), 0);
    }
}
