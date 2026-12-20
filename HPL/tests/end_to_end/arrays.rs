use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{
    FlowExecutionLimits, IrExecutionLimits, RuntimeLimits, execute_flow_source, execute_ir_source,
};
use language_compiler::semantic_analysis::check_source;
use std::path::{Path, PathBuf};
use std::process::{Command, Output};

// ====== example_path ====== //
fn example_path(name: &str) -> PathBuf {
    Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("examples/arrays")
        .join(name)
}

// ====== run_cli ====== //
fn run_cli(command: &str, name: &str) -> Output {
    Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg(command)
        .arg(example_path(name))
        .output()
        .expect("CLI avviabile")
}

// ====== read_error_codes ====== //
fn read_error_codes(source: &str) -> Vec<&'static str> {
    check_source(source, ParseLimits::default())
        .into_iter()
        .map(|diagnostic| diagnostic.kind.describe_error().0)
        .collect()
}

// ====== assert_differential ====== //
fn assert_differential(source: &str, expected_exit: u8, expected_output: &str) {
    let ir = execute_ir_source(source, IrExecutionLimits::default());
    assert!(ir.diagnostics.is_empty(), "run-ir: {:?}", ir.diagnostics);
    assert_eq!(ir.exit_code, expected_exit);
    assert_eq!(ir.output, expected_output);

    let flow = execute_flow_source(source, FlowExecutionLimits::default());
    assert!(flow.diagnostics.is_empty(), "flow: {:?}", flow.diagnostics);
    assert_eq!(flow.exit_code, expected_exit);
    assert_eq!(flow.output, expected_output);
}

// ====== test_cli_checks_and_runs_array_example ====== //
#[test]
fn test_cli_checks_and_runs_array_example() {
    let checked = run_cli("check", "array_basics.hpl");
    assert!(checked.status.success(), "{:?}", checked);

    let rejected = run_cli("run", "array_basics.hpl");
    assert!(!rejected.status.success());
    assert!(String::from_utf8_lossy(&rejected.stderr).contains("errore[E0402]"));

    let executed = run_cli("run-ir", "array_basics.hpl");
    assert_eq!(executed.status.code(), Some(17));
    assert_eq!(String::from_utf8_lossy(&executed.stdout), "17\n");
    assert!(executed.stderr.is_empty());
}

// ====== test_cli_checks_and_runs_full_language_tour ====== //
#[test]
fn test_cli_checks_and_runs_full_language_tour() {
    let path =
        Path::new(env!("CARGO_MANIFEST_DIR")).join("examples/showcase/full_language_tour.hpl");
    let checked = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(&path)
        .output()
        .expect("CLI avviabile");
    assert!(checked.status.success(), "{:?}", checked);

    let executed = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("run-ir")
        .arg(&path)
        .output()
        .expect("CLI avviabile");
    assert_eq!(executed.status.code(), Some(24), "{:?}", executed);
    assert!(executed.stderr.is_empty());
    let stdout = String::from_utf8_lossy(&executed.stdout);
    assert!(stdout.contains("Ciao Mike! Avanzamento: 100%"), "{stdout}");
    assert!(stdout.contains("base=12 fat=24 ok_ciclo=8"), "{stdout}");
    assert!(stdout.contains("array=95 copia=100 byte=11"), "{stdout}");
}

// ====== test_arrays_copy_and_borrow_semantics_match_in_ir_and_flow ====== //
#[test]
fn test_arrays_copy_and_borrow_semantics_match_in_ir_and_flow() {
    let source = r#"
int globale[3] = [1, 2, 3];

function void raddoppia_primo(&let int dati[3]) {
    let dati[0] = dati[0] * 2;
}

function leggi_somma(&int dati[3]): int {
    return dati[0] + dati[1] + dati[2];
}

int main() {
    int a[3] = [10, 20, 30];
    int b[3] = a;
    let b[0] = 1;
    raddoppia_primo(&let a);
    int bytes[2]: u8 = [u8(4); 2];
    int totale = leggi_somma(&a) + b[0] + globale[2] + i32(bytes[1]);
    print("%d\n", totale);
    return totale;
}
"#;
    assert_differential(source, 78, "78\n");
}

// ====== test_arrays_in_structs_and_structs_in_arrays_match_in_ir_and_flow ====== //
#[test]
fn test_arrays_in_structs_and_structs_in_arrays_match_in_ir_and_flow() {
    let source = r#"
struct Coppia {
    int a;
    int b;
}

struct Contenitore {
    int valori[2];
}

int main() {
    Contenitore c = Contenitore([3, 5]);
    let c.valori[0] = 7;
    Coppia lista[2] = [Coppia(1, 2); 2];
    let lista[1].b = 9;
    int risultato = c.valori[0] + c.valori[1] + lista[0].b + lista[1].b;
    return risultato;
}
"#;
    assert_differential(source, 23, "");
}

// ====== test_array_parser_errors_and_hostile_nesting ====== //
#[test]
fn test_array_parser_errors_and_hostile_nesting() {
    assert_eq!(
        read_error_codes("int main() { int a[4 = [1, 2, 3, 4]; return 0; }"),
        vec!["E0118"]
    );
    assert_eq!(
        read_error_codes("int main() { int a[n] = [1]; return 0; }"),
        vec!["E0119"]
    );
    let deep = format!(
        "int main() {{ int x = {}0{}; return 0; }}",
        "[".repeat(80),
        "]".repeat(80)
    );
    let codes = read_error_codes(&deep);
    assert!(codes.contains(&"E0113"), "{codes:?}");
}

// ====== test_array_semantic_errors ====== //
#[test]
fn test_array_semantic_errors() {
    assert!(read_error_codes("int main() { int a[0] = [0; 0]; return 0; }").contains(&"E1201"));
    assert!(
        read_error_codes("int main() { int a[1025] = [0; 1025]; return 0; }").contains(&"E1201")
    );
    assert!(
        read_error_codes("int main() { buffer a[2] = [buffer_new(1); 2]; return 0; }")
            .contains(&"E1202")
    );
    assert!(read_error_codes("int main() { int m[2][3] = [0; 2]; return 0; }").contains(&"E1202"));
    assert!(read_error_codes("int main() { int a[3] = [1, 2]; return 0; }").contains(&"E1203"));
    assert!(read_error_codes("int main() { int a[3] = [0; 2]; return 0; }").contains(&"E1203"));
    assert!(
        read_error_codes("int main() { int x = 1; int y = x[0]; return y; }").contains(&"E1204")
    );
    assert!(
        read_error_codes("int main() { int a[2] = [1, 2]; int y = a[true]; return y; }")
            .contains(&"E1205")
    );
    assert!(
        read_error_codes("int main() { const int a[2] = [1, 2]; let a[0] = 3; return 0; }")
            .contains(&"E0206")
    );
    assert!(
        read_error_codes("function void f(&int a[2]) { let a[0] = 3; } int main() { return 0; }")
            .contains(&"E0206")
    );
    assert!(
        read_error_codes("struct Nodo { Nodo figli[2]; } int main() { return 0; }")
            .contains(&"E1101")
    );
    assert!(
        read_error_codes(
            "struct ConBuf { buffer b; } struct Bad { ConBuf items[2]; } int main() { return 0; }"
        )
        .contains(&"E1202")
    );
    assert!(
        read_error_codes(
            "function leggi(&int a[2]): int { return a[0]; } function void usa(&let int a[2], int x) { let a[0] = x; } int main() { int a[2] = [1, 2]; usa(&let a, leggi(&a)); return 0; }"
        )
        .contains(&"E1002")
    );
    assert!(
        read_error_codes(
            "function void usa(&let int a[2], int x) { let a[0] = x; } int main() { int a[2] = [1, 2]; usa(&let a, a[0] + 1); return 0; }"
        )
        .contains(&"E1002")
    );
}

// ====== test_array_runtime_bounds_and_quota_errors ====== //
#[test]
fn test_array_runtime_bounds_and_quota_errors() {
    let out_of_bounds = "int main() { int a[2] = [1, 2]; int i = 2; return a[i]; }";
    let ir_oob = execute_ir_source(out_of_bounds, IrExecutionLimits::default());
    assert_eq!(ir_oob.diagnostics[0].kind.describe_error().0, "E1206");
    let flow_oob = execute_flow_source(out_of_bounds, FlowExecutionLimits::default());
    assert_eq!(flow_oob.diagnostics[0].kind.describe_error().0, "E1206");

    let negative = "int main() { int a[2] = [1, 2]; int i = -1; let a[i] = 5; return 0; }";
    let ir_neg = execute_ir_source(negative, IrExecutionLimits::default());
    assert_eq!(ir_neg.diagnostics[0].kind.describe_error().0, "E1206");
    let flow_neg = execute_flow_source(negative, FlowExecutionLimits::default());
    assert_eq!(flow_neg.diagnostics[0].kind.describe_error().0, "E1206");

    let quota_source = "int main() { int a[10] = [0; 10]; return a[0]; }";
    let small_runtime = RuntimeLimits {
        maximum_array_elements: 5,
        ..RuntimeLimits::default()
    };
    let ir_quota = execute_ir_source(
        quota_source,
        IrExecutionLimits {
            runtime: small_runtime,
            ..IrExecutionLimits::default()
        },
    );
    assert_eq!(ir_quota.diagnostics[0].kind.describe_error().0, "E1207");
    let flow_quota = execute_flow_source(
        quota_source,
        FlowExecutionLimits {
            runtime: small_runtime,
            ..FlowExecutionLimits::default()
        },
    );
    assert_eq!(flow_quota.diagnostics[0].kind.describe_error().0, "E1207");

    let struct_quota_source = "struct Coppia { int a; int b; } int main() { Coppia c[4] = [Coppia(1, 2); 4]; return c[0].a; }";
    let small_struct = RuntimeLimits {
        maximum_struct_fields: 4,
        ..RuntimeLimits::default()
    };
    let ir_struct = execute_ir_source(
        struct_quota_source,
        IrExecutionLimits {
            runtime: small_struct,
            ..IrExecutionLimits::default()
        },
    );
    assert_eq!(ir_struct.diagnostics[0].kind.describe_error().0, "E0407");
    let flow_struct = execute_flow_source(
        struct_quota_source,
        FlowExecutionLimits {
            runtime: small_struct,
            ..FlowExecutionLimits::default()
        },
    );
    assert_eq!(flow_struct.diagnostics[0].kind.describe_error().0, "E0407");
}
