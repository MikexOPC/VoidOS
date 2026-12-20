use super::expand_components;
use crate::diagnostics::ErrorKind;
use crate::source_reader::SourceLimits;

// ====== test_expands_component_instance_body ====== //
#[test]
fn test_expands_component_instance_body() {
    let source = "public component Sidebar { Text { text: \"Menu\"; } } int main() { window(\"App\", 400, 300) { Sidebar sidebar { width: 120px; } } }";
    let expanded = expand_components(source, None, SourceLimits::default()).unwrap();
    assert!(!expanded.contains("public component"));
    assert!(expanded.contains("Container sidebar {"));
    assert!(expanded.contains("text: \"Menu\";"));
    assert!(expanded.contains("width: 120px;"));
}

// ====== test_expands_nested_components ====== //
#[test]
fn test_expands_nested_components() {
    let source = "public component Content { Text { text: \"Chat\"; } } public component Page { Content content {} } int main() { window(\"App\", 400, 300) { Page page {} } }";
    let expanded = expand_components(source, None, SourceLimits::default()).unwrap();
    assert!(expanded.contains("Container page {"));
    assert!(expanded.contains("Container content {"));
}

// ====== test_rejects_recursive_component ====== //
#[test]
fn test_rejects_recursive_component() {
    let source = "public component Recursive { Recursive child {} } int main() { window(\"App\", 400, 300) { Recursive root {} } }";
    assert_eq!(
        expand_components(source, None, SourceLimits::default())
            .unwrap_err()
            .kind,
        ErrorKind::UiComponent
    );
}

// ====== test_rejects_duplicate_component_with_documented_message ====== //
#[test]
fn test_rejects_duplicate_component_with_documented_message() {
    let source = "public component Sidebar {} public component Sidebar {}";
    let error = expand_components(source, None, SourceLimits::default()).unwrap_err();
    assert_eq!(
        error.span.start.byte_offset,
        source.rfind("component").unwrap()
    );
    assert_eq!(
        error.kind.describe_error(),
        (
            "E1402",
            "Componente UI non valido.",
            "Controlla definizione, nome, import e ricorsione del componente."
        )
    );
}

// ====== test_preserves_component_as_variable_name ====== //
#[test]
fn test_preserves_component_as_variable_name() {
    let source = "int component = 1; int main() { return component; }";
    assert_eq!(
        expand_components(source, None, SourceLimits::default()).unwrap(),
        source
    );
}

// ====== test_imports_versioned_sidebar_and_chat ====== //
#[test]
fn test_imports_versioned_sidebar_and_chat() {
    let directory =
        std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("examples/ui/composition");
    let source = std::fs::read_to_string(directory.join("main.hpl")).unwrap();
    let expanded = expand_components(&source, Some(&directory), SourceLimits::default()).unwrap();
    assert!(expanded.contains("Container sidebar {"));
    assert!(expanded.contains("Container chat {"));
}

// ====== test_parses_maximized_window_dimensions ====== //
#[test]
fn test_parses_maximized_window_dimensions() {
    let window = crate::ui::window_parser::find_and_parse_window(
        "int main() { window(\"App\", 400, 300 -> 1920, 1080) {} }",
    )
    .unwrap()
    .unwrap();
    assert_eq!(window.maximized_size, Some((1920, 1080)));
}

// ====== test_rejects_window_dimensions_with_documented_message ====== //
#[test]
fn test_rejects_window_dimensions_with_documented_message() {
    let error =
        crate::ui::window_parser::find_and_parse_window("window(\"App\", 400, 300 -> 0, 1080) {}")
            .unwrap_err();
    assert_eq!(
        error.kind.describe_error(),
        (
            "E1403",
            "Dimensioni della finestra non valide.",
            "Usa interi compresi tra 1 e 4096 per ciascun asse."
        )
    );
    assert_eq!(error.span.start.byte_offset, 26);
}

// ====== test_rejects_expansion_exceeding_final_nesting_limit ====== //
#[test]
fn test_rejects_expansion_exceeding_final_nesting_limit() {
    let mut body = String::new();
    for index in 0..63 {
        body.push_str(&format!("Container nested_{index} {{ "));
    }
    body.push_str(&"} ".repeat(63));
    let source = format!(
        "public component Deep {{ {body} }} int main() {{ window(\"App\", 400, 300) {{ Deep root {{}} }} }}"
    );
    assert_eq!(
        expand_components(&source, None, SourceLimits::default())
            .unwrap_err()
            .kind,
        ErrorKind::UiComponent
    );
}

// ====== test_rejects_excessive_component_definitions ====== //
#[test]
fn test_rejects_excessive_component_definitions() {
    let source = (0..65)
        .map(|index| format!("public component Panel{index} {{}} "))
        .collect::<String>();
    assert_eq!(
        expand_components(&source, None, SourceLimits::default())
            .unwrap_err()
            .kind,
        ErrorKind::UiComponent
    );
}
