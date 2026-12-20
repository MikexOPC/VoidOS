use std::path::PathBuf;

pub struct Fixture {
    pub entry: PathBuf,
    pub expected: String,
}

// ====== create_fixture ====== //
pub fn create_fixture(file_count: usize) -> Fixture {
    let directory = PathBuf::from(env!("CARGO_MANIFEST_DIR"))
        .join("target/module_bench")
        .join(file_count.to_string());
    std::fs::create_dir_all(&directory).unwrap();
    let mut directives = String::new();
    let mut terms = vec!["0".to_owned()];
    for number in 1..file_count {
        let name = write_function_file(&directory, number);
        directives.push_str(&format!("#use \"{name}.hpl\";\n"));
        terms.push(format!("{name}()"));
    }
    let entry = directory.join("main.hpl");
    std::fs::write(
        &entry,
        format!(
            "{directives}int main() {{ print(\"%d\", {}); }}",
            terms.join(" + ")
        ),
    )
    .unwrap();
    Fixture {
        entry,
        expected: (file_count * (file_count - 1) / 2).to_string(),
    }
}

// ====== write_function_file ====== //
fn write_function_file(directory: &std::path::Path, number: usize) -> String {
    let name = format!("numero_{number}");
    std::fs::write(
        directory.join(format!("{name}.hpl")),
        format!("public function {name}(): int {{ return {number}; }}"),
    )
    .unwrap();
    name
}
