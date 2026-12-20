use std::fs;
use std::path::PathBuf;
use std::process::Command;

struct TestDirectory(PathBuf);

impl TestDirectory {
    // ====== create ====== //
    fn create(name: &str) -> Self {
        let path = std::env::temp_dir().join(format!("hpl_ui_{}_{name}", std::process::id()));
        fs::create_dir(&path).expect("directory di test creabile");
        Self(path)
    }
}

impl Drop for TestDirectory {
    // ====== drop ====== //
    fn drop(&mut self) {
        fs::remove_dir_all(&self.0).expect("directory di test eliminabile");
    }
}

// ====== test_native_build_composes_imported_ui_components ====== //
#[test]
fn test_native_build_composes_imported_ui_components() {
    let directory = TestDirectory::create("composition");
    let executable = directory.0.join("composition.exe");
    let compilation = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .args(["build", "examples/ui/composition/main.hpl", "-o"])
        .arg(&executable)
        .output()
        .unwrap();
    assert!(
        compilation.status.success(),
        "{}",
        String::from_utf8_lossy(&compilation.stderr)
    );
    let execution = Command::new(&executable)
        .env("HPL_UI_HEADLESS_FRAMES", "3")
        .output()
        .unwrap();
    assert!(execution.status.success());
}

// ====== test_check_rejects_duplicate_ui_components ====== //
#[test]
fn test_check_rejects_duplicate_ui_components() {
    let directory = TestDirectory::create("duplicate");
    let source = directory.0.join("main.hpl");
    fs::write(
        &source,
        "public component Sidebar {} public component Sidebar {} int main() { return 0; }",
    )
    .unwrap();
    let compilation = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(&source)
        .output()
        .unwrap();
    assert!(!compilation.status.success());
    assert!(
        String::from_utf8_lossy(&compilation.stderr)
            .contains("errore[E1402]: Componente UI non valido.")
    );
}

// ====== test_check_rejects_invalid_maximized_dimensions ====== //
#[test]
fn test_check_rejects_invalid_maximized_dimensions() {
    let directory = TestDirectory::create("dimensions");
    let source = directory.0.join("main.hpl");
    fs::write(
        &source,
        "int main() { window(\"App\", 400, 300 -> 0, 1080) {} return 0; }",
    )
    .unwrap();
    let compilation = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(&source)
        .output()
        .unwrap();
    assert!(!compilation.status.success());
    assert!(
        String::from_utf8_lossy(&compilation.stderr)
            .contains("errore[E1403]: Dimensioni della finestra non valide.")
    );
}
