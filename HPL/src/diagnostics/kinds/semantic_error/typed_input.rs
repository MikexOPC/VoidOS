use super::SemanticError;

const DESTINATION: (&str, &str, &str) = (
    "E0221",
    "getline richiede una destinazione modificabile.",
    "Usa getline(&let nome) oppure getline() per ottenere una stringa.",
);
const DESTINATION_TYPE: (&str, &str, &str) = (
    "E0222",
    "Il tipo della destinazione non è supportato da getline.",
    "Usa una variabile string oppure di un tipo intero.",
);
const ACCESS_CONTEXT: (&str, &str, &str) = (
    "E0223",
    "Il riferimento è consentito soltanto come destinazione di getline o dove il parametro è un riferimento.",
    "Passa un valore alle altre funzioni e usa & o &let soltanto con getline e con parametri riferimento.",
);

// ====== describe_input_error ====== //
pub(super) fn describe_input_error(
    error: SemanticError,
) -> (&'static str, &'static str, &'static str) {
    match error {
        SemanticError::InputDestination => DESTINATION,
        SemanticError::InputDestinationType => DESTINATION_TYPE,
        _ => ACCESS_CONTEXT,
    }
}
