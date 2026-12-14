use crate::evidence::results::{Value, object};
use crate::evidence::serial::SerialLog;
use std::collections::BTreeMap;

pub const SHORT_COUNT: u64 = 1000;
pub const LONG_COUNT: u64 = 100_000_000;
pub const BATCH_COUNT: u64 = 20_000_000;
pub const MAX_CPUS: u32 = 64;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum SmpJobKind {
    Pinned(u32),
    AutoSingle,
    AutoBatch(u32),
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct SmpJobPlan {
    pub kind: SmpJobKind,
    pub count: u64,
}

impl SmpJobPlan {
    // ====== command ======

    pub fn command(&self, preemptive: bool) -> String {
        match self.kind {
            SmpJobKind::Pinned(cpu) => {
                if preemptive {
                    format!("ap {} {cpu}", self.count)
                } else {
                    format!("ap {}", self.count)
                }
            }
            SmpJobKind::AutoSingle => format!("ap {} auto", self.count),
            SmpJobKind::AutoBatch(tasks) => format!("ap {} auto {tasks}", self.count),
        }
    }

    // ====== is_migratable ======

    pub fn is_migratable(&self) -> bool {
        matches!(self.kind, SmpJobKind::AutoSingle | SmpJobKind::AutoBatch(_))
    }

    // ====== expected_sum ======

    pub fn expected_sum(&self) -> u64 {
        self.count * (self.count + 1) / 2
    }
}

#[derive(Clone, Debug)]
pub struct SmpPlanner {
    cpus: u32,
    preemptive: bool,
    migrating: bool,
    round: usize,
    pinned_cursor: u32,
    migratable_cursor: u32,
}

impl SmpPlanner {
    // ====== new ======

    pub fn new(cpus: u32, preemptive: bool, migrating: bool) -> Result<Self, String> {
        if cpus == 0 ||
            cpus > MAX_CPUS
        {
            return Err(format!("Invalid SMP CPU count: {cpus}"));
        }

        Ok(Self {
            cpus,
            preemptive,
            migrating,
            round: 0,
            pinned_cursor: 0,
            migratable_cursor: 0,
        })
    }

    // ====== next_job ======

    pub fn next_job(&mut self) -> Option<SmpJobPlan> {
        if self.cpus < 2 {
            return None;
        }

        let current_round = self.round;
        self.round += 1;

        if !self.migrating {
            let cpu = if self.preemptive {
                let target = 1 + (self.pinned_cursor % (self.cpus - 1));
                self.pinned_cursor = self.pinned_cursor.wrapping_add(1);
                target
            } else {
                1
            };
            let count = if self.preemptive { LONG_COUNT } else { SHORT_COUNT };
            return Some(SmpJobPlan {
                kind: SmpJobKind::Pinned(cpu),
                count,
            });
        }

        if current_round % 3 == 2 {
            let index = self.migratable_cursor;
            self.migratable_cursor = self.migratable_cursor.wrapping_add(1);
            if index % 2 == 0 {
                let tasks = (self.cpus * 2).min(16);
                return Some(SmpJobPlan {
                    kind: SmpJobKind::AutoBatch(tasks),
                    count: BATCH_COUNT,
                });
            }
            return Some(SmpJobPlan {
                kind: SmpJobKind::AutoSingle,
                count: LONG_COUNT,
            });
        }

        let cpu = self.pinned_cursor % self.cpus;
        self.pinned_cursor = self.pinned_cursor.wrapping_add(1);
        Some(SmpJobPlan {
            kind: SmpJobKind::Pinned(cpu),
            count: LONG_COUNT,
        })
    }
}

// ====== pinned_cpu ======

pub fn pinned_cpu(cpus: u32, pinned_index: u32) -> Option<u32> {
    if cpus == 0 ||
        cpus > MAX_CPUS
    {
        return None;
    }

    Some(pinned_index % cpus)
}

// ====== validate_migration_records ======

pub fn validate_migration_records(
    log: &SerialLog,
    cpus: u32,
    plan: Option<&[SmpJobPlan]>,
) -> Result<Value, String> {
    if !log.has("KERNEL_AP_MIGRATION_READY") {
        return Ok(object(vec![]));
    }
    if cpus == 0 ||
        cpus > MAX_CPUS
    {
        return Err("Invalid migration CPU count".to_string());
    }
    if log.has("SHELL_AP_FAILED") {
        return Err("Remote AP job failed".to_string());
    }

    let allowed = if cpus == MAX_CPUS { u64::MAX } else { (1u64 << cpus) - 1 };
    let owners = log.numbers("SHELL_AP_CPU");
    let counts = log.numbers("SHELL_AP_COUNT");
    let sums = log.numbers("SHELL_AP_SUM");
    let checksums = log.numbers("SHELL_AP_CHECKSUM");
    let visits = log.numbers("SHELL_AP_CPUS");
    let migrations = log.numbers("SHELL_AP_MIGRATIONS");
    let batch_tasks = log.numbers("SHELL_AP_TASKS");

    if [counts.len(), checksums.len(), visits.len(), migrations.len()]
        .iter()
        .any(|length| *length != owners.len())
    {
        return Err("Incomplete migration job records".to_string());
    }

    if (!sums.is_empty() || plan.is_some()) &&
        sums.len() != owners.len()
    {
        return Err("Incomplete or duplicate AP sum records".to_string());
    }

    if let Some(expected_jobs) = plan {
        if owners.len() != expected_jobs.len() {
            return Err(format!(
                "AP job record count mismatch: expected {}, found {}",
                expected_jobs.len(),
                owners.len()
            ));
        }
    }

    let legacy_batch = plan.is_none() && !batch_tasks.is_empty();
    let mut checks = BTreeMap::new();
    let mut pinned_per_cpu = vec![0u64; cpus as usize];
    let mut total_migrations = 0u64;
    let mut migratable_jobs = 0u64;
    let mut migrated_jobs = 0u64;
    let mut visited_cpus = 0u64;
    let mut migrating_cpus = 0u64;
    let mut batch_cursor = 0usize;

    for index in 0..owners.len() {
        let owner = owners[index];
        let count = counts[index];
        let mask = visits[index];
        let moves = migrations[index];
        let checksum = checksums[index];

        if owner >= u64::from(cpus) ||
            mask == 0 ||
            mask & !allowed != 0 ||
            mask & (1u64 << owner) == 0 ||
            (mask.count_ones() == 1 && moves != 0)
        {
            return Err(format!("Invalid native task migration at job {index}"));
        }

        if let Some(&actual_sum) = sums.get(index) {
            let expected_sum = count
                .checked_mul(count + 1)
                .map(|value| value / 2)
                .ok_or_else(|| format!("Overflow computing expected sum at job {index}"))?;
            if actual_sum != expected_sum {
                return Err(format!("Unexpected AP sum at job {index}"));
            }
        }

        let is_batch = match plan.and_then(|jobs| jobs.get(index)) {
            Some(job) => {
                if count != job.count {
                    return Err(format!(
                        "Unexpected AP count at job {index}: expected {}, found {count}",
                        job.count
                    ));
                }
                match job.kind {
                    SmpJobKind::Pinned(target_cpu) => {
                        if owner != u64::from(target_cpu) ||
                            mask != (1u64 << target_cpu) ||
                            moves != 0
                        {
                            return Err(format!(
                                "Pinned job {index} violated CPU {target_cpu} affinity: owner={owner}, mask=0x{mask:x}, moves={moves}"
                            ));
                        }
                        pinned_per_cpu[target_cpu as usize] += 1;
                        false
                    }
                    SmpJobKind::AutoSingle => {
                        migratable_jobs += 1;
                        false
                    }
                    SmpJobKind::AutoBatch(expected_tasks) => {
                        migratable_jobs += 1;
                        let Some(&actual_tasks) = batch_tasks.get(batch_cursor) else {
                            return Err(format!("Missing batch task count at job {index}"));
                        };
                        if actual_tasks != u64::from(expected_tasks) {
                            return Err(format!(
                                "Unexpected batch task count at job {index}: expected {expected_tasks}, found {actual_tasks}"
                            ));
                        }
                        batch_cursor += 1;
                        true
                    }
                }
            }
            None => legacy_batch && index + 1 == owners.len(),
        };

        if !is_batch &&
            moves < u64::from(mask.count_ones() - 1)
        {
            return Err(format!("Invalid native task migration at job {index}"));
        }

        if let Some(expected_checksum) = checks.insert(count, checksum) {
            if expected_checksum != checksum {
                return Err(format!("Job checksum changed across CPU contexts at job {index}"));
            }
        }

        total_migrations += moves;
        visited_cpus |= mask;
        if moves != 0 {
            migrated_jobs += 1;
            migrating_cpus |= mask;
        }
    }

    if plan.is_some() &&
        batch_cursor != batch_tasks.len()
    {
        return Err(format!(
            "Unexpected extra batch task records: expected {batch_cursor}, found {}",
            batch_tasks.len()
        ));
    }

    Ok(object(vec![
        ("Jobs", Value::Number(owners.len() as u64)),
        ("MigratableJobs", Value::Number(migratable_jobs)),
        ("MigratedJobs", Value::Number(migrated_jobs)),
        ("Migrations", Value::Number(total_migrations)),
        ("VisitedCpus", Value::Number(visited_cpus)),
        ("MigratingCpus", Value::Number(migrating_cpus)),
        (
            "PinnedJobsPerCpu",
            Value::List(pinned_per_cpu.into_iter().map(Value::Number).collect()),
        ),
    ]))
}
