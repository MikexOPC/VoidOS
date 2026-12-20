use crate::runtime::RuntimeLimits;
use std::ffi::OsString;
use std::path::PathBuf;

const MAXIMUM_STEPS_OPTION: &str = "--max-steps";
const MAXIMUM_CALLS_OPTION: &str = "--max-calls";
const OPTION_PREFIX: &str = "--";

pub(super) struct RunRequest {
    pub path: PathBuf,
    pub limits: RuntimeLimits,
}

// ====== parse_run_request ====== //
pub(super) fn parse_run_request(arguments: &[OsString]) -> Result<RunRequest, String> {
    let mut limits = RuntimeLimits::default();
    let mut path = None;
    let mut remaining = arguments.iter();
    while let Some(argument) = remaining.next() {
        match argument.to_str() {
            Some(MAXIMUM_STEPS_OPTION) => {
                limits.maximum_steps = read_limit_value(MAXIMUM_STEPS_OPTION, remaining.next())?;
            }
            Some(MAXIMUM_CALLS_OPTION) => {
                limits.maximum_calls = read_limit_value(MAXIMUM_CALLS_OPTION, remaining.next())?;
            }
            Some(option) if option.starts_with(OPTION_PREFIX) => {
                return Err(format!("Opzione sconosciuta: {option}. Usa --help."));
            }
            _ if path.is_none() => path = Some(PathBuf::from(argument)),
            _ => return Err("Indicare un solo file sorgente. Usa --help.".to_string()),
        }
    }
    let path = path.ok_or_else(|| "Manca il file sorgente. Usa --help.".to_string())?;
    Ok(RunRequest { path, limits })
}

// ====== read_limit_value ====== //
fn read_limit_value(option: &str, value: Option<&OsString>) -> Result<usize, String> {
    let text = value
        .and_then(|value| value.to_str())
        .ok_or_else(|| format!("L'opzione {option} richiede un numero intero non negativo."))?;
    text.parse::<usize>().map_err(|_| {
        format!("Il valore '{text}' di {option} non è un numero intero non negativo valido.")
    })
}
