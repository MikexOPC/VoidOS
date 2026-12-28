pub mod animations;
mod components;
pub mod style_parser;
pub mod window_parser;

use crate::diagnostics::{Diagnostic, ErrorKind, Position, Span};
use crate::source_reader::{SourceLimits, read_source};
use animations::{AnimProperty, AnimationRegistry};
use std::fmt::Write;
use std::path::Path;
use style_parser::{LayoutDirection, StyleSheet, StyleWarning, TextAlign, parse_hpls};
use window_parser::{UiNode, UiNodeKind, UiWindow, find_and_parse_window, merge_styles};

pub struct UiPreprocessOutput {
    pub source: String,
    pub warnings: Vec<StyleWarning>,
    pub has_ui: bool,
}

// ====== preprocess_ui_source ====== //
pub fn preprocess_ui_source(
    source: &str,
    base_dir: Option<&Path>,
    limits: SourceLimits,
) -> Result<UiPreprocessOutput, Diagnostic> {
    if !source.contains(".hpls") && !source.contains("window") && !source.contains("component") {
        return Ok(UiPreprocessOutput {
            source: source.to_owned(),
            warnings: Vec::new(),
            has_ui: false,
        });
    }
    let expanded_source = components::expand_components(source, base_dir, limits)?;
    let (cleaned_source, hpls_paths) = extract_hpls_directives(&expanded_source);
    let mut combined_sheet = StyleSheet::default();
    for rel_path in hpls_paths {
        let Some(dir) = base_dir else {
            return Err(Diagnostic::new(
                ErrorKind::UnknownCharacter,
                Span::point(Position::default()),
            ));
        };
        let full_path = dir.join(&rel_path);
        let style_text = read_source(&full_path, limits)?;
        let parsed = parse_hpls(&style_text)?;
        if parsed.window_background.is_some() {
            combined_sheet.window_background = parsed.window_background;
        }
        combined_sheet.rules.extend(parsed.rules);
        combined_sheet.hover_rules.extend(parsed.hover_rules);
        combined_sheet.focus_rules.extend(parsed.focus_rules);
    }
    let Some(mut window) = find_and_parse_window(&cleaned_source)? else {
        return Ok(UiPreprocessOutput {
            source: cleaned_source,
            warnings: Vec::new(),
            has_ui: false,
        });
    };
    let mut warnings = Vec::new();
    merge_styles(&mut window.children, &combined_sheet, &mut warnings);
    let registry = AnimationRegistry::build(&combined_sheet, &window.children);
    let generated = generate_window_hpl(&window, combined_sheet.window_background, &registry)?;
    let mut output = String::with_capacity(cleaned_source.len() + generated.len());
    output.push_str(&cleaned_source[..window.start_offset]);
    output.push_str(&generated);
    output.push_str(&cleaned_source[window.end_offset..]);
    Ok(UiPreprocessOutput {
        source: output,
        warnings,
        has_ui: true,
    })
}

// ====== extract_hpls_directives ====== //
fn extract_hpls_directives(source: &str) -> (String, Vec<String>) {
    let mut out = String::with_capacity(source.len());
    let mut paths = Vec::new();
    for line in source.split_inclusive('\n') {
        let trimmed = line.trim();
        if let Some(rest) = trimmed.strip_prefix("#use") {
            let rest = rest.trim();
            if let Some(inner) = rest
                .strip_prefix('"')
                .and_then(|s| s.strip_suffix("\";"))
                .filter(|path| path.ends_with(".hpls"))
            {
                paths.push(inner.to_owned());
                if line.ends_with('\n') {
                    out.push('\n');
                }
                continue;
            }
        }
        out.push_str(line);
    }
    (out, paths)
}

struct EmitContext<'reg> {
    registry: &'reg AnimationRegistry,
    next_node_id: usize,
    next_button_id: i32,
    next_input_id: i32,
    next_scroll_id: i32,
}

// ====== generate_window_hpl ====== //
fn generate_window_hpl(
    window: &UiWindow,
    window_background: Option<u32>,
    registry: &AnimationRegistry,
) -> Result<String, Diagnostic> {
    let mut code = String::new();
    let title = escape_hpl_string(&window.title);
    let clear_color = window_background.unwrap_or(0x14161B);
    let _ = writeln!(
        code,
        "ui_open(\"{title}\", {}, {});",
        window.width, window.height
    );
    if let Some((width, height)) = window.maximized_size {
        let _ = writeln!(code, "ui_maximized_size({width}, {height});");
    }
    registry.emit_inits(&mut code);
    let _ = writeln!(code, "while (ui_frame()) {{");
    let _ = writeln!(code, "    ui_clear(u32({clear_color}));");
    let _ = writeln!(code, "    int _ui_px_0 = 0;");
    let _ = writeln!(code, "    int _ui_py_0 = 0;");
    let _ = writeln!(code, "    int _ui_pw_0 = ui_width();");
    let _ = writeln!(code, "    int _ui_ph_0 = ui_height();");
    let mut ctx = EmitContext {
        registry,
        next_node_id: 1,
        next_button_id: 1,
        next_input_id: 0,
        next_scroll_id: 0,
    };
    emit_nodes(
        &window.children,
        0,
        (LayoutDirection::Column, 8),
        &mut ctx,
        &mut code,
    )?;
    if let (Some(param), Some(raw_key_code)) = (&window.on_key_param, &window.on_key_code) {
        let expanded = registry.expand_onclick(raw_key_code)?;
        let _ = writeln!(code, "    int {param} = ui_poll_key();");
        let _ = writeln!(code, "    while ({param} != 0) {{");
        if !expanded.trim().is_empty() {
            let _ = writeln!(code, "        {expanded}");
        }
        let _ = writeln!(code, "        let {param} = ui_poll_key();");
        let _ = writeln!(code, "    }}");
    }
    let _ = writeln!(code, "    ui_present();");
    let _ = writeln!(code, "}}");
    let _ = writeln!(code, "ui_close();");
    Ok(code)
}

// ====== emit_nodes ====== //
fn emit_nodes(
    nodes: &[UiNode],
    parent_id: usize,
    parent_layout: (LayoutDirection, i32),
    ctx: &mut EmitContext<'_>,
    code: &mut String,
) -> Result<(), Diagnostic> {
    let (parent_dir, parent_gap) = parent_layout;
    let _ = writeln!(code, "    int _ui_cx_{parent_id} = _ui_px_{parent_id};");
    let _ = writeln!(code, "    int _ui_cy_{parent_id} = _ui_py_{parent_id};");
    for node in nodes {
        let nid = ctx.next_node_id;
        ctx.next_node_id += 1;
        let id_str = node.id.as_deref();
        let pad = node.resolved_style.padding.unwrap_or(8);
        let child_dir = node
            .resolved_style
            .direction
            .unwrap_or(LayoutDirection::Column);
        let child_gap = node.resolved_style.gap.unwrap_or(8);
        let bg = node.resolved_style.background;
        let border = node.resolved_style.border.unwrap_or(0);
        let border_color = node.resolved_style.border_color.unwrap_or(0x3A4150);
        let shadow = node.resolved_style.shadow.unwrap_or(0);

        let w_expr = if let Some(slot) = ctx.registry.find_slot(id_str, AnimProperty::Width) {
            format!("ui_anim_get({slot})")
        } else if let Some(fixed_w) = node.resolved_style.width {
            fixed_w.to_string()
        } else {
            format!("(_ui_px_{parent_id} + _ui_pw_{parent_id} - _ui_cx_{parent_id})")
        };
        let h_expr = if let Some(slot) = ctx.registry.find_slot(id_str, AnimProperty::Height) {
            format!("ui_anim_get({slot})")
        } else if let Some(fixed_h) = node.resolved_style.height {
            fixed_h.to_string()
        } else {
            format!("(_ui_py_{parent_id} + _ui_ph_{parent_id} - _ui_cy_{parent_id})")
        };
        let r_expr = if let Some(slot) = ctx.registry.find_slot(id_str, AnimProperty::BorderRadius)
        {
            format!("ui_anim_get({slot})")
        } else {
            node.resolved_style.border_radius.unwrap_or(0).to_string()
        };

        let _ = writeln!(code, "    int _ui_x_{nid} = _ui_cx_{parent_id};");
        let _ = writeln!(code, "    int _ui_y_{nid} = _ui_cy_{parent_id};");
        let _ = writeln!(code, "    int _ui_w_{nid} = {w_expr};");
        let _ = writeln!(code, "    int _ui_h_{nid} = {h_expr};");
        let _ = writeln!(code, "    int _ui_r_{nid} = {r_expr};");
        let _ = writeln!(code, "    if (_ui_w_{nid} < 0) {{ let _ui_w_{nid} = 0; }}");
        let _ = writeln!(code, "    if (_ui_h_{nid} < 0) {{ let _ui_h_{nid} = 0; }}");

        let _ = writeln!(code, "    if (_ui_w_{nid} > 0 && _ui_h_{nid} > 0) {{");
        match node.kind {
            UiNodeKind::Container | UiNodeKind::Rectangle => {
                if shadow > 0 {
                    let _ = writeln!(
                        code,
                        "        ui_shadow(_ui_x_{nid}, _ui_y_{nid}, _ui_w_{nid}, _ui_h_{nid}, _ui_r_{nid}, {shadow});"
                    );
                }
                if let Some(bg_color) = bg {
                    let _ = writeln!(
                        code,
                        "        ui_rect(_ui_x_{nid}, _ui_y_{nid}, _ui_w_{nid}, _ui_h_{nid}, u32({bg_color}), {border}, u32({border_color}), _ui_r_{nid});"
                    );
                } else if border > 0 {
                    let _ = writeln!(
                        code,
                        "        ui_rect(_ui_x_{nid}, _ui_y_{nid}, _ui_w_{nid}, _ui_h_{nid}, u32(0x1B1F27), {border}, u32({border_color}), _ui_r_{nid});"
                    );
                }
                let _ = writeln!(code, "        int _ui_px_{nid} = _ui_x_{nid} + {pad};");
                let _ = writeln!(code, "        int _ui_py_{nid} = _ui_y_{nid} + {pad};");
                let _ = writeln!(
                    code,
                    "        int _ui_pw_{nid} = _ui_w_{nid} - {};",
                    pad * 2
                );
                let _ = writeln!(
                    code,
                    "        int _ui_ph_{nid} = _ui_h_{nid} - {};",
                    pad * 2
                );
                let _ = writeln!(
                    code,
                    "        if (_ui_pw_{nid} < 0) {{ let _ui_pw_{nid} = 0; }}"
                );
                let _ = writeln!(
                    code,
                    "        if (_ui_ph_{nid} < 0) {{ let _ui_ph_{nid} = 0; }}"
                );
                emit_nodes(&node.children, nid, (child_dir, child_gap), ctx, code)?;
            }
            UiNodeKind::Button => {
                let btn_id = ctx.next_button_id;
                ctx.next_button_id += 1;
                if shadow > 0 {
                    let _ = writeln!(
                        code,
                        "        ui_shadow(_ui_x_{nid}, _ui_y_{nid}, _ui_w_{nid}, _ui_h_{nid}, _ui_r_{nid}, {shadow});"
                    );
                }
                let bg_color = bg.unwrap_or(0x3B82F6);
                let hover_bg = node
                    .hover_style
                    .background
                    .unwrap_or_else(|| lighten_rgb(bg_color, 22));
                let hover_border = node.hover_style.border_color.unwrap_or(border_color);
                let _ = writeln!(
                    code,
                    "        if (ui_button({btn_id}, _ui_x_{nid}, _ui_y_{nid}, _ui_w_{nid}, _ui_h_{nid}, u32({bg_color}), u32({hover_bg}), {border}, u32({border_color}), u32({hover_border}), _ui_r_{nid})) {{"
                );
                if let Some(raw) = &node.on_click_code {
                    let expanded = ctx.registry.expand_onclick(raw)?;
                    if !expanded.trim().is_empty() {
                        let _ = writeln!(code, "            {expanded}");
                    }
                }
                let _ = writeln!(code, "        }}");
                let _ = writeln!(code, "        int _ui_px_{nid} = _ui_x_{nid};");
                let _ = writeln!(code, "        int _ui_py_{nid} = _ui_y_{nid};");
                let _ = writeln!(code, "        int _ui_pw_{nid} = _ui_w_{nid};");
                let _ = writeln!(code, "        int _ui_ph_{nid} = _ui_h_{nid};");
                emit_nodes(&node.children, nid, (LayoutDirection::Column, 0), ctx, code)?;
            }
            UiNodeKind::Text => {
                if let Some(spec) = &node.text_spec {
                    let text = escape_hpl_string(&spec.text);
                    let font = escape_hpl_string(spec.font.as_deref().unwrap_or("Segoe UI"));
                    let font_size = spec.font_size.unwrap_or(16);
                    let font_weight = spec.font_weight.unwrap_or(400);
                    let align = match spec.align.unwrap_or(TextAlign::Center) {
                        TextAlign::Left => 0,
                        TextAlign::Center => 1,
                        TextAlign::Right => 2,
                    };
                    if let Some(expr) = &spec.format_int_expr {
                        let _ = writeln!(
                            code,
                            "        ui_text_int(_ui_x_{nid}, _ui_y_{nid}, _ui_w_{nid}, _ui_h_{nid}, \"{text}\", {expr}, u32({}), {align}, \"{font}\", {font_size}, {font_weight});",
                            spec.color
                        );
                    } else {
                        let _ = writeln!(
                            code,
                            "        ui_text(_ui_x_{nid}, _ui_y_{nid}, _ui_w_{nid}, _ui_h_{nid}, \"{text}\", u32({}), {align}, \"{font}\", {font_size}, {font_weight});",
                            spec.color
                        );
                    }
                }
            }
            UiNodeKind::TextInput => {
                let input_id = ctx.next_input_id;
                ctx.next_input_id += 1;
                if shadow > 0 {
                    let _ = writeln!(
                        code,
                        "        ui_shadow(_ui_x_{nid}, _ui_y_{nid}, _ui_w_{nid}, _ui_h_{nid}, _ui_r_{nid}, {shadow});"
                    );
                }
                let bg_color = bg.unwrap_or(0xFFFFFF);
                let focus_bg = node.focus_style.background.unwrap_or(bg_color);
                let focus_border = node.focus_style.border_color.unwrap_or(0x2563EB);
                let input_border = if border > 0 { border } else { 1 };
                let spec = node.input_spec.as_ref();
                let placeholder = escape_hpl_string(
                    spec.map(|s| s.placeholder.as_str()).unwrap_or(""),
                );
                let text_color = spec
                    .and_then(|s| s.text_color)
                    .or(node.resolved_style.color)
                    .unwrap_or(0x111827);
                let placeholder_color = spec
                    .and_then(|s| s.placeholder_color)
                    .unwrap_or(0x9CA3AF);
                let font = escape_hpl_string(
                    spec.and_then(|s| s.font.as_deref()).unwrap_or("Segoe UI"),
                );
                let font_size = spec.and_then(|s| s.font_size).unwrap_or(16);
                let font_weight = spec.and_then(|s| s.font_weight).unwrap_or(400);
                let _ = writeln!(
                    code,
                    "        int _ui_ti_{nid} = ui_text_input({input_id}, _ui_x_{nid}, _ui_y_{nid}, _ui_w_{nid}, _ui_h_{nid}, u32({bg_color}), u32({focus_bg}), {input_border}, u32({border_color}), u32({focus_border}), _ui_r_{nid}, \"{placeholder}\", u32({text_color}), u32({placeholder_color}), \"{font}\", {font_size}, {font_weight});"
                );
                if let Some(raw) = &node.on_change_code {
                    let expanded = ctx.registry.expand_onclick(raw)?;
                    if !expanded.trim().is_empty() {
                        let _ = writeln!(code, "        if ((_ui_ti_{nid} % 2) != 0) {{");
                        let _ = writeln!(code, "            {expanded}");
                        let _ = writeln!(code, "        }}");
                    }
                }
                if let Some(raw) = &node.on_submit_code {
                    let expanded = ctx.registry.expand_onclick(raw)?;
                    if !expanded.trim().is_empty() {
                        let _ = writeln!(code, "        if ((_ui_ti_{nid} / 2) != 0) {{");
                        let _ = writeln!(code, "            {expanded}");
                        let _ = writeln!(code, "        }}");
                    }
                }
            }
            UiNodeKind::ScrollView => {
                let scroll_id = ctx.next_scroll_id;
                ctx.next_scroll_id += 1;
                if shadow > 0 {
                    let _ = writeln!(
                        code,
                        "        ui_shadow(_ui_x_{nid}, _ui_y_{nid}, _ui_w_{nid}, _ui_h_{nid}, _ui_r_{nid}, {shadow});"
                    );
                }
                if let Some(bg_color) = bg {
                    let _ = writeln!(
                        code,
                        "        ui_rect(_ui_x_{nid}, _ui_y_{nid}, _ui_w_{nid}, _ui_h_{nid}, u32({bg_color}), {border}, u32({border_color}), _ui_r_{nid});"
                    );
                } else if border > 0 {
                    let _ = writeln!(
                        code,
                        "        ui_rect(_ui_x_{nid}, _ui_y_{nid}, _ui_w_{nid}, _ui_h_{nid}, u32(0x1B1F27), {border}, u32({border_color}), _ui_r_{nid});"
                    );
                }
                let mut content_h: i32 = 0;
                for (ci, child) in node.children.iter().enumerate() {
                    if ci > 0 {
                        content_h += child_gap;
                    }
                    content_h += child.resolved_style.height.unwrap_or(32);
                }
                let _ = writeln!(code, "        int _ui_sv_x_{nid} = _ui_x_{nid} + {pad};");
                let _ = writeln!(code, "        int _ui_sv_y_{nid} = _ui_y_{nid} + {pad};");
                let _ = writeln!(
                    code,
                    "        int _ui_sv_w_{nid} = _ui_w_{nid} - {};",
                    pad * 2
                );
                let _ = writeln!(
                    code,
                    "        int _ui_sv_h_{nid} = _ui_h_{nid} - {};",
                    pad * 2
                );
                let _ = writeln!(
                    code,
                    "        if (_ui_sv_w_{nid} < 0) {{ let _ui_sv_w_{nid} = 0; }}"
                );
                let _ = writeln!(
                    code,
                    "        if (_ui_sv_h_{nid} < 0) {{ let _ui_sv_h_{nid} = 0; }}"
                );
                let _ = writeln!(
                    code,
                    "        int _ui_sv_off_{nid} = ui_scroll_begin({scroll_id}, _ui_sv_x_{nid}, _ui_sv_y_{nid}, _ui_sv_w_{nid}, _ui_sv_h_{nid}, {content_h});"
                );
                let _ = writeln!(code, "        int _ui_px_{nid} = _ui_sv_x_{nid};");
                let _ = writeln!(
                    code,
                    "        int _ui_py_{nid} = _ui_sv_y_{nid} - _ui_sv_off_{nid};"
                );
                let _ = writeln!(code, "        int _ui_pw_{nid} = _ui_sv_w_{nid};");
                let _ = writeln!(code, "        int _ui_ph_{nid} = {content_h};");
                emit_nodes(&node.children, nid, (LayoutDirection::Column, child_gap), ctx, code)?;
                let _ = writeln!(
                    code,
                    "        ui_scroll_end({scroll_id}, _ui_sv_x_{nid}, _ui_sv_y_{nid}, _ui_sv_w_{nid}, _ui_sv_h_{nid}, {content_h});"
                );
            }
            UiNodeKind::Image => {}
        }
        let _ = writeln!(code, "    }}");
        match parent_dir {
            LayoutDirection::Row => {
                let _ = writeln!(
                    code,
                    "    if (_ui_w_{nid} > 0) {{ let _ui_cx_{parent_id} = _ui_cx_{parent_id} + _ui_w_{nid} + {parent_gap}; }}"
                );
            }
            LayoutDirection::Column => {
                let _ = writeln!(
                    code,
                    "    if (_ui_h_{nid} > 0) {{ let _ui_cy_{parent_id} = _ui_cy_{parent_id} + _ui_h_{nid} + {parent_gap}; }}"
                );
            }
        }
    }
    Ok(())
}

// ====== lighten_rgb ====== //
fn lighten_rgb(rgb: u32, delta: u32) -> u32 {
    let r = (((rgb >> 16) & 0xFF) + delta).min(255);
    let g = (((rgb >> 8) & 0xFF) + delta).min(255);
    let b = ((rgb & 0xFF) + delta).min(255);
    (r << 16) | (g << 8) | b
}

// ====== escape_hpl_string ====== //
fn escape_hpl_string(text: &str) -> String {
    text.replace('\\', "\\\\")
        .replace('"', "\\\"")
        .replace('\n', "\\n")
}
