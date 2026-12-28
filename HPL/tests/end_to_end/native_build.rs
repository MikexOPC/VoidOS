use language_compiler::code_generator::{
    OptimizationLevel, compile_llvm_to_executable, emit_llvm_source,
};
use language_compiler::intermediate_representation::LoweringLimits;
use language_compiler::intermediate_representation::control_flow::ControlFlowLimits;
use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{IrExecutionLimits, execute_ir_source};
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

// ====== temp_exe_path ====== //
fn temp_exe_path(name: &str) -> PathBuf {
    let suffix = if cfg!(windows) { ".exe" } else { "" };
    std::env::temp_dir().join(format!("hpl_native_{name}_{}{suffix}", std::process::id()))
}

// ====== build_and_run_native ====== //
fn build_and_run_native(name: &str, source: &str) -> (Option<i32>, String) {
    let llvm_ir = emit_llvm_source(
        source,
        ParseLimits::default(),
        LoweringLimits::default(),
        ControlFlowLimits::default(),
    )
    .expect("LLVM IR generato");
    let exe_path = temp_exe_path(name);
    compile_llvm_to_executable(&llvm_ir, &exe_path, OptimizationLevel::Speed)
        .expect("compilazione nativa riuscita");
    let output = Command::new(&exe_path)
        .output()
        .expect("eseguibile avviabile");
    let _ = fs::remove_file(&exe_path);
    (
        output.status.code(),
        String::from_utf8_lossy(&output.stdout).replace("\r\n", "\n"),
    )
}

// ====== test_cli_build_emits_llvm_and_produces_working_native_exe ====== //
#[test]
fn test_cli_build_emits_llvm_and_produces_working_native_exe() {
    let source = Path::new(env!("CARGO_MANIFEST_DIR")).join("examples/runtime/first_program.hpl");
    let emitted = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .args(["build", "--emit-llvm"])
        .arg(&source)
        .output()
        .expect("CLI avviabile");
    assert!(emitted.status.success(), "{:?}", emitted);
    let ir_text = String::from_utf8_lossy(&emitted.stdout);
    assert!(ir_text.contains("define i32 @main("));
    assert!(ir_text.contains("define void @hpl_trap()"));

    let exe_path = temp_exe_path("first_program");
    let built = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("build")
        .arg("-o")
        .arg(&exe_path)
        .arg(&source)
        .output()
        .expect("CLI avviabile");
    assert!(built.status.success(), "{:?}", built);

    let native = Command::new(&exe_path).output().expect("exe avviabile");
    let _ = fs::remove_file(&exe_path);

    let ir_run = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("run-ir")
        .arg(&source)
        .output()
        .expect("CLI avviabile");
    assert_eq!(native.status.code(), ir_run.status.code());
    assert_eq!(
        String::from_utf8_lossy(&native.stdout).replace("\r\n", "\n"),
        String::from_utf8_lossy(&ir_run.stdout).replace("\r\n", "\n")
    );
}

// ====== test_native_build_matches_run_ir_on_core_language ====== //
#[test]
fn test_native_build_matches_run_ir_on_core_language() {
    let source = r#"
const int BASE = 3;
int globale = 10;

function fib(int n): int {
    if (n <= 1) {
        return n;
    }
    return fib(n - 1) + fib(n - 2);
}

function void stampa_saluto(string nome) {
    print("Ciao %s 100%%\n", nome);
}

int main() {
    int somma = 0;
    for (int i = 0; i < 6; i++) {
        if (i == 2) {
            continue;
        }
        let somma = somma + i;
    }
    int piccolo: u8 = u8(7);
    int medio: i16 = i16(12);
    int grande: i64 = i64(somma) + 100;
    int senza_segno: u32 = u32(5);
    int enorme: u64 = u64(9);
    string a = "ok";
    string b = "ok";
    bool uguale = (a == b) && (a != "no" || false);
    stampa_saluto("HPL");
    print("%d %d %d\n", fib(10), i32(grande) + i32(piccolo) + i32(medio), i32(senza_segno) + i32(enorme));
    if (uguale) {
        return BASE + globale + somma;
    }
    return 1;
}
"#;
    let ir = execute_ir_source(source, IrExecutionLimits::default());
    assert!(ir.diagnostics.is_empty(), "{:?}", ir.diagnostics);
    let (native_code, native_out) = build_and_run_native("core_tour", source);
    assert_eq!(native_code, Some(i32::from(ir.exit_code)));
    assert_eq!(native_out, ir.output);
}

// ====== test_native_build_traps_on_overflow_div_zero_conversion_and_exit_code ====== //
#[test]
fn test_native_build_traps_on_overflow_div_zero_conversion_and_exit_code() {
    let cases = [
        ("ovf", "int main() { int x = 2147483647; return x + 1; }"),
        (
            "div0",
            "int main() { int a = 10; int b = 0; return a / b; }",
        ),
        (
            "conv",
            "int main() { int a = -1; int b: u8 = u8(a); return i32(b); }",
        ),
        ("exit", "int main() { return 300; }"),
        (
            "arr_oob",
            "int main() { int a[2] = [1, 2]; int i = 2; return a[i]; }",
        ),
        (
            "arr_neg",
            "int main() { int a[2] = [1, 2]; int i = -1; let a[i] = 5; return 0; }",
        ),
    ];
    for (name, source) in cases {
        let (code, _) = build_and_run_native(name, source);
        assert_eq!(code, Some(1), "trap atteso per {name}");
    }
}

// ====== test_native_build_executes_structs_and_arrays_matching_run_ir ====== //
#[test]
fn test_native_build_executes_structs_and_arrays_matching_run_ir() {
    let source = Path::new(env!("CARGO_MANIFEST_DIR")).join("examples/arrays/array_basics.hpl");
    let exe_path = temp_exe_path("array_basics");
    let built = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("build")
        .arg("-o")
        .arg(&exe_path)
        .arg(&source)
        .output()
        .expect("CLI avviabile");
    assert!(built.status.success(), "{:?}", built);

    let native = Command::new(&exe_path).output().expect("exe avviabile");
    let _ = fs::remove_file(&exe_path);

    let ir_run = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("run-ir")
        .arg(&source)
        .output()
        .expect("CLI avviabile");
    assert_eq!(native.status.code(), Some(17));
    assert_eq!(native.status.code(), ir_run.status.code());
    assert_eq!(
        String::from_utf8_lossy(&native.stdout).replace("\r\n", "\n"),
        String::from_utf8_lossy(&ir_run.stdout).replace("\r\n", "\n")
    );
}

// ====== test_cli_build_compiles_full_language_tour_and_buffers_natively ====== //
#[test]
fn test_cli_build_compiles_full_language_tour_and_buffers_natively() {
    for (tag, relative) in [
        ("buffer_basics", "examples/ownership/buffer_basics.hpl"),
        ("struct_basics", "examples/structs/struct_basics.hpl"),
        ("full_tour", "examples/showcase/full_language_tour.hpl"),
    ] {
        let source = Path::new(env!("CARGO_MANIFEST_DIR")).join(relative);
        let exe_path = temp_exe_path(tag);
        let built = Command::new(env!("CARGO_BIN_EXE_hplc"))
            .arg("build")
            .arg("-o")
            .arg(&exe_path)
            .arg(&source)
            .output()
            .expect("CLI avviabile");
        assert!(built.status.success(), "{tag}: {:?}", built);

        let native = Command::new(&exe_path).output().expect("exe avviabile");
        let _ = fs::remove_file(&exe_path);

        let ir_run = Command::new(env!("CARGO_BIN_EXE_hplc"))
            .arg("run-ir")
            .arg(&source)
            .output()
            .expect("CLI avviabile");
        assert_eq!(native.status.code(), ir_run.status.code(), "{tag}");
        assert_eq!(
            String::from_utf8_lossy(&native.stdout).replace("\r\n", "\n"),
            String::from_utf8_lossy(&ir_run.stdout).replace("\r\n", "\n"),
            "{tag}"
        );
    }
}

// ====== test_native_build_handles_getline_and_typed_input ====== //
#[test]
fn test_native_build_handles_getline_and_typed_input() {
    let source = r#"
int main() {
    string nome = getline();
    int numero = 0;
    getline(&let numero);
    int grande: u64 = parse_u64("100");
    print("Ciao %s: %d\n", nome, numero + i32(grande));
    return numero;
}
"#;
    let llvm_ir = emit_llvm_source(
        source,
        ParseLimits::default(),
        LoweringLimits::default(),
        ControlFlowLimits::default(),
    )
    .expect("LLVM IR generato");
    let exe_path = temp_exe_path("typed_input");
    compile_llvm_to_executable(&llvm_ir, &exe_path, OptimizationLevel::Speed)
        .expect("compilazione nativa riuscita");
    let mut child = Command::new(&exe_path)
        .stdin(std::process::Stdio::piped())
        .stdout(std::process::Stdio::piped())
        .spawn()
        .expect("exe avviabile");
    use std::io::Write;
    child
        .stdin
        .as_mut()
        .expect("stdin")
        .write_all(b"Mike\n25\n")
        .expect("scrittura stdin");
    let output = child.wait_with_output().expect("attesa exe");
    let _ = fs::remove_file(&exe_path);
    assert_eq!(output.status.code(), Some(25));
    assert_eq!(
        String::from_utf8_lossy(&output.stdout).replace("\r\n", "\n"),
        "Ciao Mike: 125\n"
    );
}

// ====== test_native_build_reclaims_buffer_memory_deterministically ====== //
#[test]
fn test_native_build_reclaims_buffer_memory_deterministically() {
    let source = r#"
struct Contenitore {
    buffer dati;
}

function passa(buffer b): buffer {
    return b;
}

function usa_e_rilascia(): int {
    buffer temporaneo = buffer_new(524288);
    return buffer_len(&temporaneo);
}

int main() {
    int totale = 0;
    for (int i = 0; i < 8; i++) {
        buffer a = buffer_new(524288);
        buffer b = passa(a);
        Contenitore c = Contenitore(b);
        let totale = totale + buffer_len(&c.dati) / 524288;
        let totale = totale + usa_e_rilascia() / 524288;
    }
    return totale;
}
"#;
    let (code, _) = build_and_run_native("buffer_reclaim", source);
    assert_eq!(code, Some(16));
}

// ====== test_native_build_drops_buffers_on_inner_block_exit_and_reclaims_dynamic_strings ====== //
#[test]
fn test_native_build_drops_buffers_on_inner_block_exit_and_reclaims_dynamic_strings() {
    let block_source = r#"
int main() {
    int ok = 0;
    {
        buffer a = buffer_new(716800);
        let ok = ok + buffer_len(&a) / 716800;
    }
    buffer b = buffer_new(716800);
    let ok = ok + buffer_len(&b) / 716800;
    return ok;
}
"#;
    let (code, _) = build_and_run_native("block_drop", block_source);
    assert_eq!(code, Some(2));

    let string_source = r#"
int main() {
    int count = 0;
    for (int i = 0; i < 160; i++) {
        string riga = getline();
        string copia = riga;
        if (copia == riga) {
            let count = count + 1;
        }
    }
    return count;
}
"#;
    let llvm_ir = emit_llvm_source(
        string_source,
        ParseLimits::default(),
        LoweringLimits::default(),
        ControlFlowLimits::default(),
    )
    .expect("LLVM IR generato");
    let exe_path = temp_exe_path("string_rc");
    compile_llvm_to_executable(&llvm_ir, &exe_path, OptimizationLevel::Speed)
        .expect("compilazione nativa riuscita");
    let mut child = Command::new(&exe_path)
        .stdin(std::process::Stdio::piped())
        .stdout(std::process::Stdio::piped())
        .spawn()
        .expect("exe avviabile");
    let line = format!("{}\n", "a".repeat(8192));
    let payload = line.repeat(160);
    use std::io::Write;
    child
        .stdin
        .as_mut()
        .expect("stdin")
        .write_all(payload.as_bytes())
        .expect("scrittura stdin");
    let output = child.wait_with_output().expect("attesa exe");
    let _ = fs::remove_file(&exe_path);
    assert_eq!(output.status.code(), Some(160));
}

// ====== test_native_build_negative_traps_and_compiler_fuzz_resilience ====== //
#[test]
fn test_native_build_negative_traps_and_compiler_fuzz_resilience() {
    let traps = [
        (
            "buf_neg",
            "int main() { buffer b = buffer_new(-1); return 0; }",
        ),
        (
            "buf_oob",
            "int main() { buffer b = buffer_new(2); return i32(buffer_get(&b, 2)); }",
        ),
        (
            "buf_quota",
            "int main() { buffer a = buffer_new(600000); buffer b = buffer_new(600000); return buffer_len(&a) + buffer_len(&b); }",
        ),
        ("parse_bad", "int main() { return parse_int(\"12x\"); }"),
        (
            "parse_ovf",
            "int main() { return parse_int(\"999999999999\"); }",
        ),
    ];
    for (name, source) in traps {
        let (code, _) = build_and_run_native(name, source);
        assert_eq!(code, Some(1), "trap atteso per {name}");
    }

    let hostile_inputs = [
        "",
        "\u{feff}",
        "\0int main() {}",
        "int main() { int a[999999999999999999999999999] = [0; 1]; }",
        "struct A { A b[2]; } int main() { return 0; }",
        "int main() { let x[0].y[1].z = [[[[[1]]]]]; }",
        "function f(int a[2]): int[3] { return [1, 2, 3; 4]; }",
        "\"unterminated\nint main() {}",
    ];
    for sample in hostile_inputs {
        let _ = language_compiler::semantic_analysis::check_source(sample, ParseLimits::default());
    }
}

// ====== test_primitive_types_i8_u16_float_double_char_match_across_engines ====== //
#[test]
fn test_primitive_types_i8_u16_float_double_char_match_across_engines() {
    let source = r#"
struct Misura {
    float peso;
    double distanza;
    char codice;
}

function somma_d(double a, double b): double {
    return a + b;
}

int main() {
    int piccolo: i8 = -100;
    int porta: u16 = 60000;
    int p_i8: i8 = parse_i8("-42");
    int p_u16: u16 = parse_u16("65535");
    print("int %d %d %d %d\n", piccolo, porta, p_i8, p_u16);

    float f1 = 1.5;
    float f2 = -0.5;
    float fsum = f1 + f2;
    double d1 = 3.25;
    double d2 = somma_d(d1, double(f1));
    double div = d2 / 2.0;
    print("flt %f %f %f\n", fsum, d2, div);

    double nan_val = 0.0 / 0.0;
    int nan_ok = 0;
    if (nan_val != nan_val) {
        let nan_ok = 1;
    }

    char ascii = 'A';
    char acc = 'è';
    char euro = '€';
    int euro_code: u32 = u32(euro);
    print("chr %c %c %c %d\n", ascii, acc, euro, euro_code);

    Misura m = Misura(2.5, 10.75, 'Z');
    float arr[2] = [1.25, 2.75];
    let arr[0] = arr[0] + m.peso;
    print("comp %f %f %c\n", arr[0], m.distanza, m.codice);

    int troncato = int(div);
    if (ascii < 'B' && euro_code == 8364 && nan_ok == 1 && troncato == 2) {
        return int(fsum) + troncato + 40;
    }
    return 1;
}
"#;
    let ir = execute_ir_source(source, IrExecutionLimits::default());
    assert!(ir.diagnostics.is_empty(), "{:?}", ir.diagnostics);
    let flow = language_compiler::runtime::execute_flow_source(
        source,
        language_compiler::runtime::FlowExecutionLimits::default(),
    );
    assert!(flow.diagnostics.is_empty(), "{:?}", flow.diagnostics);
    let (native_code, native_out) = build_and_run_native("primitive_types", source);

    assert_eq!(ir.exit_code, 43);
    assert_eq!(flow.exit_code, 43);
    assert_eq!(native_code, Some(43));
    assert_eq!(ir.output, flow.output);
    assert_eq!(native_out, ir.output);
    assert!(native_out.contains("int -100 60000 -42 65535\n"));
    assert!(native_out.contains("flt 1.000000 4.750000 2.375000\n"));
    assert!(native_out.contains("chr A è € 8364\n"));
    assert!(native_out.contains("comp 3.750000 10.750000 Z\n"));
}

// ====== test_primitive_types_negative_cases_and_traps ====== //
#[test]
fn test_primitive_types_negative_cases_and_traps() {
    let invalid_sources = [
        "int main() { float a = 1.0; double b = 2.0; double c = a + b; return 0; }",
        "int main() { char a = 'A'; char b = 'B'; char c = a + b; return 0; }",
        "int main() { if ('A') { return 1; } return 0; }",
        "int main() { float x = 1.0; x++; return 0; }",
        "int main() { char c = ''; return 0; }",
        "int main() { char c = 'ab'; return 0; }",
    ];
    for source in invalid_sources {
        let report =
            language_compiler::semantic_analysis::check_source(source, ParseLimits::default());
        assert!(!report.is_empty(), "errore semantico atteso per: {source}");
    }

    let traps = [
        (
            "nan_to_int",
            "int main() { double x = 0.0 / 0.0; return int(x); }",
        ),
        (
            "inf_to_int",
            "int main() { double x = 1.0 / 0.0; return int(x); }",
        ),
        (
            "float_to_i8_ovf",
            "int main() { int x: i8 = i8(200.0); return i32(x); }",
        ),
    ];
    for (name, source) in traps {
        let ir = execute_ir_source(source, IrExecutionLimits::default());
        assert!(!ir.diagnostics.is_empty(), "errore IR atteso per {name}");
        let (code, _) = build_and_run_native(name, source);
        assert_eq!(code, Some(1), "trap nativo atteso per {name}");
    }
}

// ====== test_modulo_logical_bitwise_shift_and_radix_literals_match_across_engines ====== //
#[test]
fn test_modulo_logical_bitwise_shift_and_radix_literals_match_across_engines() {
    let source = r#"
int main() {
    int resto_pos = 17 % 5;
    int resto_neg = (-7) % 3;
    bool pronto = false;
    int flag_not = 0;
    if (!pronto && !(1 == 2)) {
        let flag_not = 1;
    }

    int maschera: u8 = 0b00001111;
    int invertita: u8 = ~maschera;
    int meno_uno = ~0;

    int r: u32 = 0xFF;
    int g: u32 = 0x80;
    int b: u32 = 0x12;
    int colore: u32 = (r << 16) | (g << 8) | b;
    int verde: u32 = (colore >> 8) & 0xFF;
    int xor_val: u32 = 0b1100 ^ 0b1010;

    int neg_i8: i8 = -8;
    int arith_shr: i8 = neg_i8 >> 1;

    int stato: u32 = 0x84;
    int prec_ok = 0;
    if (stato & 0x80 != 0 && 1 + 2 << 1 == 6 && (0x0F | 0xF0 & 0x33) == 0x3F) {
        let prec_ok = 1;
    }

    print("ops %d %d %d %d %d %d %d %d %d\n",
        resto_pos, resto_neg, flag_not, invertita, meno_uno, verde, xor_val, arith_shr, prec_ok);
    return resto_pos + flag_not + prec_ok + int(xor_val) + 10;
}
"#;
    let ir = execute_ir_source(source, IrExecutionLimits::default());
    assert!(ir.diagnostics.is_empty(), "{:?}", ir.diagnostics);
    let flow = language_compiler::runtime::execute_flow_source(
        source,
        language_compiler::runtime::FlowExecutionLimits::default(),
    );
    assert!(flow.diagnostics.is_empty(), "{:?}", flow.diagnostics);
    let (native_code, native_out) = build_and_run_native("bitwise_ops", source);

    assert_eq!(ir.exit_code, 20);
    assert_eq!(flow.exit_code, 20);
    assert_eq!(native_code, Some(20));
    assert_eq!(ir.output, flow.output);
    assert_eq!(native_out, ir.output);
    assert_eq!(native_out, "ops 2 -1 1 240 -1 128 6 -4 1\n");
}

// ====== test_modulo_and_shift_negative_cases_and_traps ====== //
#[test]
fn test_modulo_and_shift_negative_cases_and_traps() {
    let invalid_sources = [
        "int main() { bool x = !5; return 0; }",
        "int main() { bool x = ~true; return 0; }",
        "int main() { double x = 1.5 % 0.5; return 0; }",
        "int main() { double x = 1.0 & 2.0; return 0; }",
        "int main() { int x = 0x; return 0; }",
        "int main() { int x = 0b102; return 0; }",
    ];
    for source in invalid_sources {
        let report =
            language_compiler::semantic_analysis::check_source(source, ParseLimits::default());
        assert!(!report.is_empty(), "errore atteso per: {source}");
    }

    let traps = [
        ("rem_zero", "int main() { return 10 % 0; }"),
        (
            "rem_min",
            "int main() { int a: i8 = -128; int b: i8 = -1; return i32(a % b); }",
        ),
        ("shl_oob", "int main() { return 1 << 32; }"),
        ("shr_neg", "int main() { return 8 >> (-1); }"),
        (
            "shl_u8_oob",
            "int main() { int a: u8 = 1; int s: u8 = 8; return i32(a << s); }",
        ),
    ];
    for (name, source) in traps {
        let ir = execute_ir_source(source, IrExecutionLimits::default());
        assert!(!ir.diagnostics.is_empty(), "errore IR atteso per {name}");
        let (code, _) = build_and_run_native(name, source);
        assert_eq!(code, Some(1), "trap nativo atteso per {name}");
    }
}

// ====== test_ui_hpls_builds_native_window_and_warns_on_duplicate_property ====== //
#[test]
fn test_ui_hpls_builds_native_window_and_warns_on_duplicate_property() {
    let example = Path::new(env!("CARGO_MANIFEST_DIR")).join("examples/ui/first_window.hpl");
    let exe_path = temp_exe_path("first_window");
    let built = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("build")
        .arg("-o")
        .arg(&exe_path)
        .arg(&example)
        .output()
        .expect("CLI avviabile");
    assert!(
        built.status.success(),
        "build UI fallita: {}",
        String::from_utf8_lossy(&built.stderr)
    );
    let run = Command::new(&exe_path)
        .env("HPL_UI_HEADLESS_FRAMES", "2")
        .output()
        .expect("exe UI avviabile");
    let _ = fs::remove_file(&exe_path);
    assert_eq!(run.status.code(), Some(0));

    let temp_dir = std::env::temp_dir().join(format!("hpl_ui_warn_{}", std::process::id()));
    let _ = fs::create_dir_all(&temp_dir);
    fs::write(
        temp_dir.join("dup.hpls"),
        "#box { width: 100px; background: #112233; }\n",
    )
    .expect("scrittura hpls");
    let main_path = temp_dir.join("main.hpl");
    fs::write(
        &main_path,
        "#use \"dup.hpls\";\nint main() { window(\"W\", 320, 240) { Rectangle box { width: 150px; } } return 0; }\n",
    )
    .expect("scrittura main");
    let checked = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(&main_path)
        .output()
        .expect("check avviabile");
    let _ = fs::remove_dir_all(&temp_dir);
    assert!(checked.status.success());
    let stderr = String::from_utf8_lossy(&checked.stderr);
    assert!(
        stderr.contains("W1401") && stderr.contains("width"),
        "warning W1401 atteso, ottenuto: {stderr}"
    );

    let bad_text_id =
        "int main() { window(\"W\", 200, 200) { Text mio_id { text: \"no\"; } } return 0; }";
    let err = language_compiler::ui::preprocess_ui_source(
        bad_text_id,
        None,
        language_compiler::source_reader::SourceLimits::default(),
    );
    assert!(err.is_err(), "Text con ID deve produrre errore");

    let agent_example = Path::new(env!("CARGO_MANIFEST_DIR")).join("examples/ui/agent_layout.hpl");
    let agent_exe = temp_exe_path("agent_layout");
    let agent_built = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("build")
        .arg("-o")
        .arg(&agent_exe)
        .arg(&agent_example)
        .output()
        .expect("CLI avviabile");
    assert!(
        agent_built.status.success(),
        "build agent UI fallita: {}",
        String::from_utf8_lossy(&agent_built.stderr)
    );
    let agent_run = Command::new(&agent_exe)
        .env("HPL_UI_HEADLESS_FRAMES", "4")
        .output()
        .expect("exe agent UI avviabile");
    let _ = fs::remove_file(&agent_exe);
    assert_eq!(agent_run.status.code(), Some(0));

    let bad_anim = "int main() { window(\"W\", 200, 200) { Button b { width: 80px; height: 30px; OnClick { animation: inesistente(); } } } return 0; }";
    let anim_err = language_compiler::ui::preprocess_ui_source(
        bad_anim,
        None,
        language_compiler::source_reader::SourceLimits::default(),
    );
    assert!(
        anim_err.is_err(),
        "animazione non definita in .hpls deve produrre errore"
    );
}

// ====== test_ui_text_input_focus_and_on_key ====== //
#[test]
fn test_ui_text_input_focus_and_on_key() {
    let temp_dir = std::env::temp_dir().join(format!("hpl_ui_c1_{}", std::process::id()));
    let _ = fs::create_dir_all(&temp_dir);
    fs::write(
        temp_dir.join("c1.hpls"),
        "window { background: #F5F7FA; }\n#search { width: 220px; height: 36px; background: #FFFFFF; border: 1px; border_color: #CBD5E1; border_radius: 6px; }\n#search:focus { background: #EFF6FF; border_color: #2563EB; }\n",
    )
    .expect("scrittura c1.hpls");
    let main_path = temp_dir.join("c1.hpl");
    fs::write(
        &main_path,
        "#use \"c1.hpls\";\nint main() {\n    int keys = 0;\n    int enter_seen = 0;\n    window(\"C1\", 320, 200) {\n        on_key(k) {\n            let keys = keys + 1;\n            if (k == 13) {\n                let enter_seen = 1;\n            }\n        }\n        Column root {\n            TextInput search {\n                placeholder: \"Cerca...\";\n                on_change {\n                    let keys = keys + 100;\n                }\n                on_submit {\n                    let enter_seen = 2;\n                }\n            }\n        }\n    }\n    ui_input_set(0, \"voidos\");\n    string got = ui_input_get(0);\n    print(\"C1 keys=%d enter=%d val=%s\\n\", keys, enter_seen, got);\n    return 0;\n}\n",
    )
    .expect("scrittura c1.hpl");
    let exe_path = temp_exe_path("ui_c1_text_input");
    let built = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("build")
        .arg("-o")
        .arg(&exe_path)
        .arg(&main_path)
        .output()
        .expect("CLI avviabile");
    let _ = fs::remove_dir_all(&temp_dir);
    assert!(
        built.status.success(),
        "build UI C1 fallita: {}",
        String::from_utf8_lossy(&built.stderr)
    );
    let run = Command::new(&exe_path)
        .env("HPL_UI_HEADLESS_FRAMES", "2")
        .env("HPL_UI_HEADLESS_KEYS", "ab\n")
        .output()
        .expect("exe UI C1 avviabile");
    let _ = fs::remove_file(&exe_path);
    assert_eq!(run.status.code(), Some(0));
    let stdout = String::from_utf8_lossy(&run.stdout);
    assert!(
        stdout.contains("C1 keys=3 enter=1 val=voidos"),
        "output C1 inatteso: {stdout}"
    );
}

// ====== test_ui_scroll_view_and_clipping ====== //
#[test]
fn test_ui_scroll_view_and_clipping() {
    let temp_dir = std::env::temp_dir().join(format!("hpl_ui_c2_{}", std::process::id()));
    let _ = fs::create_dir_all(&temp_dir);
    fs::write(
        temp_dir.join("c2.hpls"),
        "window { background: #F5F7FA; }\n#list { width: 200px; height: 100px; padding: 0px; gap: 4px; background: #FFFFFF; border: 1px; border_color: #CBD5E1; }\n#r1 { height: 40px; background: #E2E8F0; }\n#r2 { height: 40px; background: #CBD5E1; }\n#r3 { height: 40px; background: #94A3B8; }\n#r4 { height: 40px; background: #64748B; }\n#r5 { height: 40px; background: #475569; }\n#r6 { height: 40px; background: #334155; }\n",
    )
    .expect("scrittura c2.hpls");
    let main_path = temp_dir.join("c2.hpl");
    fs::write(
        &main_path,
        "#use \"c2.hpls\";\nint main() {\n    int s_wheel = 0;\n    int s_clamped = 0;\n    int pass = 0;\n    window(\"C2\", 240, 140) {\n        ScrollView list {\n            Rectangle r1 {}\n            Rectangle r2 {}\n            Rectangle r3 {}\n            Rectangle r4 {}\n            Rectangle r5 {}\n            Rectangle r6 {}\n        }\n        on_key(k) {\n            if (pass == 0) {\n                let s_wheel = ui_scroll_get(0);\n                ui_scroll_set(0, 999);\n                let pass = 1;\n            } else {\n                let s_clamped = ui_scroll_get(0);\n            }\n        }\n    }\n    ui_clip_push(0, 0, 50, 50);\n    ui_clip_pop();\n    print(\"C2 wheel=%d clamped=%d\\n\", s_wheel, s_clamped);\n    return 0;\n}\n",
    )
    .expect("scrittura c2.hpl");
    let exe_path = temp_exe_path("ui_c2_scroll_view");
    let built = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("build")
        .arg("-o")
        .arg(&exe_path)
        .arg(&main_path)
        .output()
        .expect("CLI avviabile");
    let _ = fs::remove_dir_all(&temp_dir);
    assert!(
        built.status.success(),
        "build UI C2 fallita: {}",
        String::from_utf8_lossy(&built.stderr)
    );
    let run = Command::new(&exe_path)
        .env("HPL_UI_HEADLESS_FRAMES", "2")
        .env("HPL_UI_HEADLESS_SCROLL", "-2")
        .env("HPL_UI_HEADLESS_KEYS", "a")
        .output()
        .expect("exe UI C2 avviabile");
    let _ = fs::remove_file(&exe_path);
    assert_eq!(run.status.code(), Some(0));
    let stdout = String::from_utf8_lossy(&run.stdout);
    assert!(
        stdout.contains("C2 wheel=64 clamped=0"),
        "output C2 inatteso: {stdout}"
    );
}

// ====== test_enum_and_when_match_across_engines ====== //
#[test]
fn test_enum_and_when_match_across_engines() {
    let source = r#"
enum Stato {
    Pronto,
    InCorso,
    Errore,
}

struct Job {
    int id;
    Stato stato;
}

int chiamate = 0;

function descrivi(Stato s): int {
    when (s) {
        Stato.Pronto -> {
            return 10;
        }
        Stato.InCorso -> {
            return 20;
        }
        Stato.Errore -> {
            return 30;
        }
    }
}

function prossimo_stato(): Stato {
    let chiamate = chiamate + 1;
    return Stato.InCorso;
}

int main() {
    Stato lista[3] = [Stato.Pronto, Stato.InCorso, Stato.Errore];
    Job j = Job(7, lista[2]);
    int punti = descrivi(lista[0]) + descrivi(j.stato);

    int bonus = 0;
    when (prossimo_stato()) {
        Stato.InCorso -> {
            let bonus = 5;
        }
        _ -> {
            let bonus = 1;
        }
    }

    int codice = -1;
    int esito = 0;
    when (codice) {
        -1 -> {
            let esito = 4;
        }
        200 -> {
            let esito = 9;
        }
        _ -> {
            let esito = 0;
        }
    }

    int uguale = 0;
    if (j.stato == Stato.Errore && lista[0] != Stato.Errore) {
        let uguale = 1;
    }

    print("enum %d %d %d %d %d\n", punti, bonus, esito, chiamate, uguale);
    return punti + bonus + esito + chiamate + uguale;
}
"#;
    let ir = execute_ir_source(source, IrExecutionLimits::default());
    assert!(ir.diagnostics.is_empty(), "{:?}", ir.diagnostics);
    let flow = language_compiler::runtime::execute_flow_source(
        source,
        language_compiler::runtime::FlowExecutionLimits::default(),
    );
    assert!(flow.diagnostics.is_empty(), "{:?}", flow.diagnostics);
    let (native_code, native_out) = build_and_run_native("enum_when", source);

    assert_eq!(ir.exit_code, 51);
    assert_eq!(flow.exit_code, 51);
    assert_eq!(native_code, Some(51));
    assert_eq!(ir.output, flow.output);
    assert_eq!(native_out, ir.output);
    assert_eq!(native_out, "enum 40 5 4 1 1\n");
}

// ====== test_enum_and_when_negative_cases ====== //
#[test]
fn test_enum_and_when_negative_cases() {
    let invalid_sources = [
        "enum A { X, Y } int main() { int n = A.X; return 0; }",
        "enum A { X, Y } enum B { X, Y } int main() { A a = B.X; return 0; }",
        "enum A { X, Y } int main() { A a = A.Z; return 0; }",
        "enum A { X, Y } int main() { A a = A.X; when (a) { A.X -> { return 1; } } return 0; }",
        "enum A { X, Y } int main() { A a = A.X; when (a) { A.X -> { return 1; } A.X -> { return 2; } _ -> { return 0; } } return 0; }",
        "int main() { int n = 1; when (n) { 1 -> { return 1; } } return 0; }",
    ];
    for source in invalid_sources {
        let report =
            language_compiler::semantic_analysis::check_source(source, ParseLimits::default());
        assert!(!report.is_empty(), "errore semantico atteso per: {source}");
    }
}

// ====== test_std_strings_match_across_engines ====== //
#[test]
fn test_std_strings_match_across_engines() {
    let source = r#"
int main() {
    string saluto = str_concat("Ciao ", "HPL");
    int len = str_len(saluto);
    int primo = i32(str_byte_at(saluto, 0));
    string parte = str_slice(saluto, 5, 8);
    string num = int_to_str(len * 10 + 2);
    string finale = str_concat(parte, str_concat("-", num));
    print("%s|%d|%d\n", finale, len, primo);
    return len + 10;
}
"#;
    let ir = execute_ir_source(source, IrExecutionLimits::default());
    assert!(ir.diagnostics.is_empty(), "{:?}", ir.diagnostics);
    let flow = language_compiler::runtime::execute_flow_source(
        source,
        language_compiler::runtime::FlowExecutionLimits::default(),
    );
    assert!(flow.diagnostics.is_empty(), "{:?}", flow.diagnostics);
    let (native_code, native_out) = build_and_run_native("std_strings", source);

    assert_eq!(ir.exit_code, 18);
    assert_eq!(flow.exit_code, 18);
    assert_eq!(native_code, Some(18));
    assert_eq!(ir.output, flow.output);
    assert_eq!(native_out, ir.output);
    assert_eq!(native_out, "HPL-82|8|67\n");
}

// ====== test_native_args_file_io_and_sys_exec ====== //
#[test]
fn test_native_args_file_io_and_sys_exec() {
    let source = r#"
int main() {
    if (arg_count() < 2) {
        return 2;
    }
    string path = arg_get(1);
    string payload = str_concat("HPL-", int_to_str(2026));
    if (!file_write(path, payload)) {
        return 3;
    }
    if (!file_exists(path)) {
        return 4;
    }
    string letto = file_read(path);
    int rc = sys_exec("cmd /c exit 0");
    if (letto == "HPL-2026" && rc == 0) {
        print("io:%s:%d\n", letto, str_len(letto));
        return 0;
    }
    return 5;
}
"#;
    let llvm_ir = emit_llvm_source(
        source,
        ParseLimits::default(),
        LoweringLimits::default(),
        ControlFlowLimits::default(),
    )
    .expect("LLVM IR generato");
    let exe_path = temp_exe_path("std_io");
    compile_llvm_to_executable(&llvm_ir, &exe_path, OptimizationLevel::Speed)
        .expect("compilazione nativa riuscita");
    let data_path = std::env::temp_dir().join(format!("hpl_std_io_{}.txt", std::process::id()));
    let output = Command::new(&exe_path)
        .arg(&data_path)
        .output()
        .expect("eseguibile avviabile");
    let _ = fs::remove_file(&exe_path);
    let _ = fs::remove_file(&data_path);
    assert_eq!(output.status.code(), Some(0));
    assert_eq!(
        String::from_utf8_lossy(&output.stdout).replace("\r\n", "\n"),
        "io:HPL-2026:8\n"
    );

    let traps = [
        (
            "str_oob",
            "int main() { return i32(str_byte_at(\"hi\", 5)); }",
        ),
        (
            "slice_oob",
            "int main() { string s = str_slice(\"hi\", 1, 5); return str_len(s); }",
        ),
        (
            "arg_oob",
            "int main() { string a = arg_get(99); return str_len(a); }",
        ),
    ];
    for (name, bad) in traps {
        let (code, _) = build_and_run_native(name, bad);
        assert_eq!(code, Some(1), "trap nativo atteso per {name}");
    }
}

// ====== test_dynamic_lists_match_across_engines ====== //
#[test]
fn test_dynamic_lists_match_across_engines() {
    let source = r#"
enum TokenKind {
    Ident,
    Number,
}

struct Token {
    TokenKind kind;
    int line;
}

function void aggiungi_token(&let list<Token> tokens, TokenKind k, int line) {
    list_push(&let tokens, Token(k, line));
}

function conta_righe(&list<Token> tokens): int {
    int somma = 0;
    int i = 0;
    int n = list_len(&tokens);
    while (i < n) {
        Token t = tokens[i];
        let somma = somma + t.line;
        i++;
    }
    return somma;
}

function crea_numeri(): list<int> {
    list<int> xs = list_new();
    int i = 0;
    while (i < 12) {
        list_push(&let xs, i * 2);
        i++;
    }
    return xs;
}

int main() {
    list<int> numeri = crea_numeri();
    let numeri[0] = 100;
    int ultimo = list_pop(&let numeri);
    print("nums:%d:%d:%d\n", list_len(&numeri), numeri[0], ultimo);

    list<Token> tokens = list_new();
    aggiungi_token(&let tokens, TokenKind.Ident, 3);
    aggiungi_token(&let tokens, TokenKind.Number, 7);
    let tokens[1] = Token(TokenKind.Ident, 10);
    int righe = conta_righe(&tokens);
    list<Token> spostata = tokens;
    Token estratto = list_pop(&let spostata);
    print("tok:%d:%d\n", righe, estratto.line);

    list<string> nomi = list_new();
    list_push(&let nomi, str_concat("hpl_", int_to_str(1)));
    list_push(&let nomi, str_concat("hpl_", int_to_str(2)));
    let nomi[0] = str_concat(nomi[0], "_ok");
    print("str:%s:%s:%d\n", nomi[0], nomi[1], list_len(&nomi));
    return 0;
}
"#;
    let ir = execute_ir_source(source, IrExecutionLimits::default());
    assert!(ir.diagnostics.is_empty(), "{:?}", ir.diagnostics);
    let flow = language_compiler::runtime::execute_flow_source(
        source,
        language_compiler::runtime::FlowExecutionLimits::default(),
    );
    assert!(flow.diagnostics.is_empty(), "{:?}", flow.diagnostics);
    let (native_code, native_out) = build_and_run_native("dynamic_lists", source);

    assert_eq!(ir.exit_code, 0);
    assert_eq!(flow.exit_code, 0);
    assert_eq!(native_code, Some(0));
    assert_eq!(ir.output, flow.output);
    assert_eq!(native_out, ir.output);
    assert_eq!(
        native_out,
        "nums:11:100:22\ntok:13:10\nstr:hpl_1_ok:hpl_2:2\n"
    );
}

// ====== test_dynamic_lists_negative_cases_and_traps ====== //
#[test]
fn test_dynamic_lists_negative_cases_and_traps() {
    let invalid_sources = [
        "int main() { list<buffer> xs = list_new(); return 0; }",
        "list<int> g = list_new(); int main() { return 0; }",
        "int main() { list<int> xs = list_new(); list_push(xs, 1); return 0; }",
        "int main() { list<int> xs = list_new(); int n = list_len(xs); return n; }",
    ];
    for source in invalid_sources {
        let report =
            language_compiler::semantic_analysis::check_source(source, ParseLimits::default());
        assert!(!report.is_empty(), "errore semantico atteso per: {source}");
    }

    let use_after_move = r#"
int main() {
    list<int> a = list_new();
    list<int> b = a;
    return list_len(&a);
}
"#;
    let cfg_check = emit_llvm_source(
        use_after_move,
        ParseLimits::default(),
        LoweringLimits::default(),
        ControlFlowLimits::default(),
    );
    assert!(
        cfg_check.is_err(),
        "use-after-move su list<int> deve fallire nella CFG"
    );

    let traps = [
        (
            "list_oob",
            "int main() { list<int> xs = list_new(); list_push(&let xs, 1); return xs[5]; }",
        ),
        (
            "list_neg",
            "int main() { list<int> xs = list_new(); list_push(&let xs, 1); return xs[-1]; }",
        ),
        (
            "list_pop_empty",
            "int main() { list<int> xs = list_new(); return list_pop(&let xs); }",
        ),
    ];
    for (name, bad) in traps {
        let ir = execute_ir_source(bad, IrExecutionLimits::default());
        assert!(!ir.diagnostics.is_empty(), "errore IR atteso per {name}");
        let (code, _) = build_and_run_native(name, bad);
        assert_eq!(code, Some(1), "trap nativo atteso per {name}");
    }
}

// ====== build_project_native ====== //
fn build_project_native(name: &str, entry_path: &std::path::Path) -> PathBuf {
    let exe_path = temp_exe_path(name);
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("build")
        .arg(entry_path)
        .arg("-o")
        .arg(&exe_path)
        .output()
        .expect("hplc build avviabile");
    assert!(
        output.status.success(),
        "hplc build fallito per {name}:\nstdout: {}\nstderr: {}",
        String::from_utf8_lossy(&output.stdout),
        String::from_utf8_lossy(&output.stderr)
    );
    exe_path
}

// ====== test_self_hosted_lexer_matches_rust_lexer_on_itself ====== //
#[test]
fn test_self_hosted_lexer_matches_rust_lexer_on_itself() {
    let lexer_entry = std::path::Path::new("self_host/lexer.hpl");
    let target_file = std::path::Path::new("self_host/compiler/lexer_lib.hpl");
    let source = fs::read_to_string(target_file).expect("self_host/compiler/lexer_lib.hpl leggibile");
    let rust_lexed = language_compiler::lexer::lex_source(
        &source,
        language_compiler::source_reader::SourceLimits::default(),
    );
    assert!(
        rust_lexed.diagnostics.is_empty(),
        "diagnostiche lexer Rust: {:?}",
        rust_lexed.diagnostics
    );

    let exe_path = build_project_native("self_host_lexer", lexer_entry);
    let output = Command::new(&exe_path)
        .arg(target_file)
        .output()
        .expect("eseguibile lexer self-hosted avviabile");
    let _ = fs::remove_file(&exe_path);

    let stdout = String::from_utf8_lossy(&output.stdout).replace("\r\n", "\n");
    assert_eq!(output.status.code(), Some(0), "stdout: {stdout}");
    let expected_prefix = format!("TOKENS:{} ", rust_lexed.tokens.len());
    assert!(
        stdout.starts_with(&expected_prefix) && stdout.contains("ERR:0\n"),
        "atteso prefisso {expected_prefix:?} con ERR:0, ottenuto: {stdout:?}"
    );
}

// ====== test_self_hosted_parser_parses_itself_and_lexer ====== //
#[test]
fn test_self_hosted_parser_parses_itself_and_lexer() {
    let parser_entry = std::path::Path::new("self_host/parser.hpl");
    let exe_path = build_project_native("self_host_parser", parser_entry);

    for target in ["self_host/parser.hpl", "self_host/compiler/lexer_lib.hpl"] {
        let source = fs::read_to_string(target).expect("file leggibile");
        let rust_parsed = language_compiler::parser::parse_source(&source, ParseLimits::default());
        assert!(
            rust_parsed.diagnostics.is_empty(),
            "diagnostiche parser Rust su {target}: {:?}",
            rust_parsed.diagnostics
        );
        let output = Command::new(&exe_path)
            .arg(target)
            .output()
            .expect("eseguibile parser self-hosted avviabile");
        let stdout = String::from_utf8_lossy(&output.stdout).replace("\r\n", "\n");
        assert_eq!(
            output.status.code(),
            Some(0),
            "su {target} stdout: {stdout}"
        );
        let expected = format!(
            "FN:{} STRUCT:{} ENUM:{}",
            rust_parsed.program.functions.len(),
            rust_parsed.program.structs.len(),
            rust_parsed.program.enums.len()
        );
        assert!(
            stdout.contains(&expected) && stdout.contains("ERR:0\n"),
            "su {target} atteso {expected:?} con ERR:0, ottenuto: {stdout:?}"
        );
    }
    let _ = fs::remove_file(&exe_path);
}

// ====== test_self_hosted_hplc_compiles_and_runs_native_program ====== //
#[test]
fn test_self_hosted_hplc_compiles_and_runs_native_program() {
    let hplc_entry = std::path::Path::new("self_host/hplc.hpl");
    let stage1_exe = build_project_native("hplc_stage1", hplc_entry);

    let sample_src = r#"
enum Stato {
    Zero,
    Attivo,
    Finito,
}

struct Punto {
    int x;
    int y;
    string label;
}

function void sposta(&let Punto p, int dx) {
    let p.x = p.x + dx;
}

function somma_punti(&list<Punto> punti): int {
    int tot = 0;
    int i = 0;
    int n = list_len(&punti);
    while (i < n) {
        Punto p = punti[i];
        let tot = tot + p.x + p.y;
        i++;
    }
    return tot;
}

function fib(int n): int {
    if (n <= 1) {
        return n;
    }
    return fib(n - 1) + fib(n - 2);
}

function codice_stato(Stato s): int {
    when (s) {
        Stato.Zero -> { return 0; }
        Stato.Attivo -> { return 10; }
        _ -> { return 20; }
    }
}

int main() {
    int f = fib(10);
    int sum = 0;
    int i = 0;
    while (i < 20) {
        if (i == 10) {
            break;
        } else if (i == 5) {
            i++;
            continue;
        }
        let sum = sum + i;
        i++;
    }
    int bits = ((3 << 2) | 1) ^ 5;
    int fsum = 0;
    for (int k = 0; k < 5; k++) {
        let fsum = fsum + k;
    }
    int bonus = 0;
    if (2 + 2 == 4) {
        let bonus = 'A';
    } else {
        let bonus = 999;
    }
    int big: i64 = i64(100000) * i64(100000);
    double d = 1.5 + double(float(2.5));
    int big_ok = 0;
    if (big > i64(1000000) && d == 4.0) {
        let big_ok = 1;
    }
    int nums[4] = [1, 2, 3, 4];
    let nums[1] = 20;
    int zeros[3] = [0; 3];
    int arr_sum = nums[0] + nums[1] + nums[2] + nums[3] + zeros[2];

    buffer buf = buffer_new(4);
    buffer_set(&let buf, 0, u8(7));
    buffer_set(&let buf, 1, u8(9));
    buffer copia = buffer_copy(&buf);
    int buf_val = i32(buffer_get(&copia, 0)) + i32(buffer_get(&buf, 1)) + buffer_len(&copia);

    int hx = 0x1A;
    int bn = 0b1010;
    int p_i8: i8 = parse_i8("-42");
    int p_u16: u16 = parse_u16("60000");
    int p_i64: i64 = parse_i64("12345678901");
    int par3 = hx + bn + i32(p_i8) + i32(p_u16);
    int par3_ok = 0;
    if (par3 == 59994 && p_i64 == i64(12345678901)) {
        let par3_ok = 1;
    }

    Stato st = Stato.Attivo;
    int sc = codice_stato(st);

    string tag = str_concat("HPL_", int_to_str(3));
    Punto a = Punto(2, 3, tag);
    sposta(&let a, 5);

    list<Punto> lista = list_new();
    list_push(&let lista, a);
    list_push(&let lista, Punto(10, 20, "ok"));
    let lista[1] = Punto(10, 30, "ok");
    int tot = somma_punti(&lista);
    Punto ultimo = list_pop(&let lista);

    print("fib10=%d sum=%d bits=%d st=%d tot=%d fsum=%d bonus=%d flt=%f arr=%d buf=%d p3=%d tag=%s last=%s len=%d\n", f, sum, bits, sc, tot, fsum, bonus, d, arr_sum, buf_val, par3, a.label, ultimo.label, list_len(&lista));
    if (f == 55 && sum == 40 && bits == 8 && sc == 10 && tot == 50 && fsum == 10 && bonus == 65 && big_ok == 1 && arr_sum == 28 && buf_val == 20 && par3_ok == 1 && tag == "HPL_3" && ultimo.y == 30) {
        return 42;
    }
    return 1;
}
"#;
    let sample_path =
        std::env::temp_dir().join(format!("hpl_stage1_sample_{}.hpl", std::process::id()));
    let compiled_exe = temp_exe_path("compiled_by_hpl");
    let compiled_ll = compiled_exe.with_extension("exe.ll");
    fs::write(&sample_path, sample_src).expect("sample scrivibile");

    let compile_out = Command::new(&stage1_exe)
        .arg(&sample_path)
        .arg(&compiled_exe)
        .output()
        .expect("hplc_stage1 avviabile");
    assert!(
        compile_out.status.success(),
        "hplc_stage1 fallito:\nstdout: {}\nstderr: {}",
        String::from_utf8_lossy(&compile_out.stdout),
        String::from_utf8_lossy(&compile_out.stderr)
    );

    let stage2_exe = temp_exe_path("hplc_stage2");
    let stage2_ll = stage2_exe.with_extension("exe.ll");
    let bootstrap_out = Command::new(&stage1_exe)
        .arg(hplc_entry)
        .arg(&stage2_exe)
        .output()
        .expect("hplc_stage1 bootstrap avviabile");
    assert!(
        bootstrap_out.status.success(),
        "bootstrap Stage 1 -> Stage 2 fallito:\nstdout: {}\nstderr: {}",
        String::from_utf8_lossy(&bootstrap_out.stdout),
        String::from_utf8_lossy(&bootstrap_out.stderr)
    );

    let stage3_ll = temp_exe_path("hplc_stage3").with_extension("ll");
    let stage3_emit = Command::new(&stage2_exe)
        .arg("--emit-llvm")
        .arg(hplc_entry)
        .arg(&stage3_ll)
        .output()
        .expect("hplc_stage2 --emit-llvm avviabile");
    assert!(
        stage3_emit.status.success(),
        "bootstrap Stage 2 -> Stage 3 fallito:\nstdout: {}\nstderr: {}",
        String::from_utf8_lossy(&stage3_emit.stdout),
        String::from_utf8_lossy(&stage3_emit.stderr)
    );
    let ir_stage2 = fs::read_to_string(&stage2_ll).expect("IR stage 2 leggibile");
    let ir_stage3 = fs::read_to_string(&stage3_ll).expect("IR stage 3 leggibile");
    assert_eq!(
        ir_stage2, ir_stage3,
        "fixed-point Stage 3 fallito: l'LLVM IR di Stage 2 e Stage 3 deve coincidere byte-per-byte"
    );

    let stage2_sample_exe = temp_exe_path("compiled_by_stage2");
    let stage2_sample_ll = stage2_sample_exe.with_extension("exe.ll");
    let stage2_compile = Command::new(&stage2_exe)
        .arg("--stats")
        .arg(&sample_path)
        .arg(&stage2_sample_exe)
        .output()
        .expect("hplc_stage2 avviabile");
    let stats_stdout = String::from_utf8_lossy(&stage2_compile.stdout).replace("\r\n", "\n");
    assert!(
        stage2_compile.status.success(),
        "hplc_stage2 fallito:\nstdout: {stats_stdout}\nstderr: {}",
        String::from_utf8_lossy(&stage2_compile.stderr)
    );
    assert!(
        stats_stdout.contains("OPT folded=") && stats_stdout.contains("dead_branches=1"),
        "attese statistiche di constant folding e dead-branch elimination, ottenuto: {stats_stdout:?}"
    );

    let bad_src_path =
        std::env::temp_dir().join(format!("hpl_stage2_bad_{}.hpl", std::process::id()));
    let bad_ll_path =
        std::env::temp_dir().join(format!("hpl_stage2_bad_{}.ll", std::process::id()));
    fs::write(&bad_src_path, "int main() { return sconosciuta; }\n").expect("bad src scrivibile");
    let bad_out = Command::new(&stage2_exe)
        .arg("--emit-llvm")
        .arg(&bad_src_path)
        .arg(&bad_ll_path)
        .output()
        .expect("hplc_stage2 diag avviabile");
    let _ = fs::remove_file(&bad_src_path);
    let _ = fs::remove_file(&bad_ll_path);
    let bad_stdout = String::from_utf8_lossy(&bad_out.stdout).replace("\r\n", "\n");
    assert!(!bad_out.status.success());
    assert!(
        bad_stdout.contains("HPLC_ERR L1:") && bad_stdout.contains("variabile non dichiarata"),
        "attesa diagnostica con riga/colonna, ottenuto: {bad_stdout:?}"
    );

    let lex_out = Command::new(&stage2_exe)
        .arg("lex")
        .arg("self_host/compiler/lexer_lib.hpl")
        .output()
        .expect("hplc_stage2 lex avviabile");
    let lex_stdout = String::from_utf8_lossy(&lex_out.stdout).replace("\r\n", "\n");
    assert!(
        lex_out.status.success() && lex_stdout.contains("ERR:0"),
        "hplc_stage2 lex fallito: {lex_stdout:?}"
    );

    let chk_ok = Command::new(&stage2_exe)
        .arg("check")
        .arg(hplc_entry)
        .output()
        .expect("hplc_stage2 check avviabile");
    let chk_ok_stdout = String::from_utf8_lossy(&chk_ok.stdout).replace("\r\n", "\n");
    assert!(
        chk_ok.status.success() && chk_ok_stdout.contains("CHECK OK"),
        "hplc_stage2 check su hplc.hpl fallito: {chk_ok_stdout:?}"
    );

    let const_src =
        std::env::temp_dir().join(format!("hpl_stage2_const_{}.hpl", std::process::id()));
    fs::write(
        &const_src,
        "int main() { const int x = 1; let x = 2; return x; }\n",
    )
    .expect("const src scrivibile");
    let const_out = Command::new(&stage2_exe)
        .arg("check")
        .arg(&const_src)
        .output()
        .expect("hplc_stage2 check const avviabile");
    let _ = fs::remove_file(&const_src);
    let const_stdout = String::from_utf8_lossy(&const_out.stdout).replace("\r\n", "\n");
    assert!(
        !const_out.status.success() && const_stdout.contains("costante"),
        "atteso errore immutabilità const, ottenuto: {const_stdout:?}"
    );

    let uam_src = std::env::temp_dir().join(format!("hpl_stage2_uam_{}.hpl", std::process::id()));
    fs::write(
        &uam_src,
        "int main() { list<int> a = list_new(); list<int> b = a; return list_len(&a); }\n",
    )
    .expect("uam src scrivibile");
    let uam_out = Command::new(&stage2_exe)
        .arg("check")
        .arg(&uam_src)
        .output()
        .expect("hplc_stage2 check uam avviabile");
    let _ = fs::remove_file(&uam_src);
    let uam_stdout = String::from_utf8_lossy(&uam_out.stdout).replace("\r\n", "\n");
    assert!(
        !uam_out.status.success() && uam_stdout.contains("use-after-move"),
        "atteso errore use-after-move, ottenuto: {uam_stdout:?}"
    );

    let run_out = Command::new(&compiled_exe)
        .output()
        .expect("eseguibile generato da hplc_stage1 avviabile");
    let run_stage2_out = Command::new(&stage2_sample_exe)
        .output()
        .expect("eseguibile generato da hplc_stage2 avviabile");
    let _ = fs::remove_file(&stage1_exe);
    let _ = fs::remove_file(&stage2_exe);
    let _ = fs::remove_file(&stage2_ll);
    let _ = fs::remove_file(&stage3_ll);
    let _ = fs::remove_file(&sample_path);
    let _ = fs::remove_file(&compiled_exe);
    let _ = fs::remove_file(&compiled_ll);
    let _ = fs::remove_file(&stage2_sample_exe);
    let _ = fs::remove_file(&stage2_sample_ll);

    let stdout = String::from_utf8_lossy(&run_out.stdout).replace("\r\n", "\n");
    let stdout2 = String::from_utf8_lossy(&run_stage2_out.stdout).replace("\r\n", "\n");
    assert_eq!(run_out.status.code(), Some(42), "stdout: {stdout}");
    assert_eq!(run_stage2_out.status.code(), Some(42), "stdout2: {stdout2}");
    assert_eq!(
        stdout,
        "fib10=55 sum=40 bits=8 st=10 tot=50 fsum=10 bonus=65 flt=4.000000 arr=28 buf=20 p3=59994 tag=HPL_3 last=ok len=1\n"
    );
    assert_eq!(stdout2, stdout);
}

// ====== test_list_memory_reclaim_and_discard_in_loop ====== //
#[test]
fn test_list_memory_reclaim_and_discard_in_loop() {
    let source = r#"
int main() {
    list<string> nomi = list_new();
    int round = 0;
    while (round < 80) {
        int i = 0;
        while (i < 20) {
            list_push(&let nomi, str_concat("item_", int_to_str(i)));
            i++;
        }
        list_pop(&let nomi);
        let nomi = list_new();
        round++;
    }
    print("reclaim:%d\n", list_len(&nomi));
    return 0;
}
"#;
    let (code, out) = build_and_run_native("list_reclaim", source);
    assert_eq!(code, Some(0));
    assert_eq!(out, "reclaim:0\n");
}
