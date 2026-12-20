use super::{convert_error, flow_error_kind};
use language_compiler::diagnostics::ControlFlowError;
use language_compiler::intermediate_representation::PrimitiveType;
use language_compiler::intermediate_representation::control_flow::{
    ControlFlowLimits, convert_to_control_flow,
};

// ====== test_flow_rejects_entry_point_without_integer_result ====== //
#[test]
fn test_flow_rejects_entry_point_without_integer_result() {
    let mut program = super::lower_program("int main() {}");
    program.functions[0].result_type = PrimitiveType::Void;
    let error = convert_to_control_flow(&program, ControlFlowLimits::default())
        .expect_err("main senza risultato intero");
    assert_eq!(error.kind, flow_error_kind(ControlFlowError::Unsupported));
}

// ====== test_flow_limits_steps_at_exact_boundary ====== //
#[test]
fn test_flow_limits_steps_at_exact_boundary() {
    let source = "int main() { int numero = 1; }";
    for maximum_steps in 0..=3 {
        let limits = ControlFlowLimits {
            maximum_steps,
            ..ControlFlowLimits::default()
        };
        let program = super::lower_program(source);
        let result =
            language_compiler::intermediate_representation::control_flow::convert_to_control_flow(
                &program, limits,
            );
        if maximum_steps == 3 {
            assert!(result.is_ok());
        } else {
            let error = result.expect_err("limite dei passi");
            assert_eq!(error.kind, flow_error_kind(ControlFlowError::LimitExceeded));
        }
    }
}

// ====== test_flow_limits_temporaries_and_blocks ====== //
#[test]
fn test_flow_limits_temporaries_and_blocks() {
    let source = "int main() { int numero = 1; }";
    let few_temporaries = ControlFlowLimits {
        maximum_temporaries: 0,
        ..ControlFlowLimits::default()
    };
    let few_blocks = ControlFlowLimits {
        maximum_blocks: 1,
        ..ControlFlowLimits::default()
    };
    for limits in [few_temporaries, few_blocks] {
        let error = convert_error(source, limits);
        assert_eq!(error.kind, flow_error_kind(ControlFlowError::LimitExceeded));
    }
}

// ====== test_flow_error_messages_are_exact ====== //
#[test]
fn test_flow_error_messages_are_exact() {
    let expected = [
        (
            ControlFlowError::Unsupported,
            "E0901",
            "Il costrutto non è ancora convertito nella rappresentazione a blocchi.",
            "Usa un programma intermedio con main di tipo intero.",
        ),
        (
            ControlFlowError::LimitExceeded,
            "E0902",
            "Limite della rappresentazione a blocchi superato.",
            "Riduci il programma o aumenta i limiti della rappresentazione a blocchi.",
        ),
        (
            ControlFlowError::InvalidReference,
            "E0903",
            "Il riferimento a blocco, temporaneo, binding o funzione non è valido.",
            "Usa solo indici esistenti nella stessa funzione e nello stesso programma.",
        ),
        (
            ControlFlowError::TypeMismatch,
            "E0904",
            "I tipi dei temporanei o dei binding non sono compatibili con l'operazione.",
            "Usa operandi del tipo richiesto dall'operazione.",
        ),
        (
            ControlFlowError::UseBeforeDefinition,
            "E0905",
            "Un temporaneo viene letto prima di essere definito su ogni percorso.",
            "Definisci il temporaneo in un passo che precede la lettura su ogni percorso.",
        ),
        (
            ControlFlowError::ScopeMismatch,
            "E0906",
            "Gli scope aperti non sono coerenti con i percorsi del grafo.",
            "Chiudi ogni scope aperto prima del ritorno e mantieni la stessa profondità nei punti di unione.",
        ),
        (
            ControlFlowError::UnavailableBinding,
            "E0907",
            "Un binding viene usato quando non è disponibile su ogni percorso.",
            "Dichiara il binding prima dell'uso e non usarlo dopo la fine del suo scope.",
        ),
        (
            ControlFlowError::DuplicateDeclaration,
            "E0908",
            "Un binding viene dichiarato mentre è ancora disponibile.",
            "Chiudi lo scope del binding prima di dichiararlo di nuovo.",
        ),
        (
            ControlFlowError::TemporaryReadTwice,
            "E0909",
            "Un temporaneo viene letto più di una volta.",
            "Ogni temporaneo si legge una sola volta: calcola di nuovo il valore o copialo.",
        ),
    ];
    for (error, code, message, suggestion) in expected {
        assert_eq!(error.describe_error(), (code, message, suggestion));
    }
}
