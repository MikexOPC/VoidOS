use super::style_parser::StyleSheet;
use super::window_parser::UiNode;
use crate::diagnostics::{Diagnostic, ErrorKind, Position, Span};
use std::collections::BTreeMap;
use std::fmt::Write;

#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
pub enum AnimProperty {
    Width,
    Height,
    BorderRadius,
}

#[derive(Clone, Debug)]
pub struct AnimAction {
    pub slot: i32,
    pub target: i32,
    pub duration_ms: i32,
}

#[derive(Default)]
pub struct AnimationRegistry {
    slots: BTreeMap<(String, AnimProperty), i32>,
    initial_values: BTreeMap<i32, i32>,
    actions: BTreeMap<String, Vec<AnimAction>>,
    next_slot: i32,
}

impl AnimationRegistry {
    // ====== build ====== //
    pub fn build(sheet: &StyleSheet, nodes: &[UiNode]) -> Self {
        let mut registry = Self::default();
        for rule in &sheet.rules {
            for anim in &rule.animations {
                let mut list = Vec::new();
                if let Some(target_w) = anim.target.width {
                    let slot = registry.allocate_slot(&rule.id, AnimProperty::Width);
                    list.push(AnimAction {
                        slot,
                        target: target_w,
                        duration_ms: anim.duration_ms,
                    });
                }
                if let Some(target_h) = anim.target.height {
                    let slot = registry.allocate_slot(&rule.id, AnimProperty::Height);
                    list.push(AnimAction {
                        slot,
                        target: target_h,
                        duration_ms: anim.duration_ms,
                    });
                }
                if let Some(target_r) = anim.target.border_radius {
                    let slot = registry.allocate_slot(&rule.id, AnimProperty::BorderRadius);
                    list.push(AnimAction {
                        slot,
                        target: target_r,
                        duration_ms: anim.duration_ms,
                    });
                }
                registry.actions.insert(anim.name.clone(), list);
            }
        }
        registry.collect_initials(nodes);
        registry
    }

    // ====== allocate_slot ====== //
    fn allocate_slot(&mut self, id: &str, prop: AnimProperty) -> i32 {
        if let Some(&slot) = self.slots.get(&(id.to_owned(), prop)) {
            return slot;
        }
        let slot = self.next_slot;
        self.next_slot += 1;
        self.slots.insert((id.to_owned(), prop), slot);
        slot
    }

    // ====== collect_initials ====== //
    fn collect_initials(&mut self, nodes: &[UiNode]) {
        for node in nodes {
            if let Some(id) = &node.id {
                if let Some(&slot) = self.slots.get(&(id.clone(), AnimProperty::Width)) {
                    self.initial_values
                        .insert(slot, node.resolved_style.width.unwrap_or(200));
                }
                if let Some(&slot) = self.slots.get(&(id.clone(), AnimProperty::Height)) {
                    self.initial_values
                        .insert(slot, node.resolved_style.height.unwrap_or(100));
                }
                if let Some(&slot) = self.slots.get(&(id.clone(), AnimProperty::BorderRadius)) {
                    self.initial_values
                        .insert(slot, node.resolved_style.border_radius.unwrap_or(0));
                }
            }
            self.collect_initials(&node.children);
        }
    }

    // ====== find_slot ====== //
    pub fn find_slot(&self, id: Option<&str>, prop: AnimProperty) -> Option<i32> {
        let id = id?;
        self.slots.get(&(id.to_owned(), prop)).copied()
    }

    // ====== emit_inits ====== //
    pub fn emit_inits(&self, code: &mut String) {
        for (&slot, &initial) in &self.initial_values {
            let _ = writeln!(code, "ui_anim_init({slot}, {initial});");
        }
    }

    // ====== expand_onclick ====== //
    pub fn expand_onclick(&self, raw: &str) -> Result<String, Diagnostic> {
        let mut out = String::new();
        let mut rest = raw;
        while !rest.is_empty() {
            let Some(pos) = find_animation_statement(rest) else {
                out.push_str(rest);
                break;
            };
            out.push_str(&rest[..pos]);
            let after_kw = rest[pos + 9..].trim_start();
            if let Some(single) = after_kw.strip_prefix(':') {
                let Some(semi) = single.find(';') else {
                    return Err(anim_error());
                };
                let call = single[..semi].trim();
                self.emit_animation_call(call, &mut out)?;
                rest = &single[semi + 1..];
            } else if let Some(block) = after_kw.strip_prefix('{') {
                let Some(close) = block.find('}') else {
                    return Err(anim_error());
                };
                for part in block[..close].split(';') {
                    let trimmed = part.trim();
                    if !trimmed.is_empty() {
                        self.emit_animation_call(trimmed, &mut out)?;
                    }
                }
                rest = &block[close + 1..];
            } else {
                out.push_str(&rest[pos..pos + 9]);
                rest = &rest[pos + 9..];
            }
        }
        Ok(out)
    }

    // ====== emit_animation_call ====== //
    fn emit_animation_call(&self, call: &str, out: &mut String) -> Result<(), Diagnostic> {
        let name = call.strip_suffix("()").ok_or_else(anim_error)?.trim();
        let actions = self.actions.get(name).ok_or_else(anim_error)?;
        for action in actions {
            let _ = writeln!(
                out,
                "ui_anim_start({}, {}, {});",
                action.slot, action.target, action.duration_ms
            );
        }
        Ok(())
    }
}

// ====== find_animation_statement ====== //
fn find_animation_statement(text: &str) -> Option<usize> {
    let bytes = text.as_bytes();
    let mut i = 0usize;
    let mut in_string = false;
    while i < bytes.len() {
        if bytes[i] == b'"' {
            in_string = !in_string;
            i += 1;
            continue;
        }
        if !in_string && text[i..].starts_with("//") {
            while i < bytes.len() && bytes[i] != b'\n' {
                i += 1;
            }
            continue;
        }
        if !in_string && text[i..].starts_with("animation") {
            let before_ok =
                i == 0 || !(bytes[i - 1].is_ascii_alphanumeric() || bytes[i - 1] == b'_');
            let after = text[i + 9..].trim_start();
            if before_ok && (after.starts_with(':') || after.starts_with('{')) {
                return Some(i);
            }
        }
        i += 1;
    }
    None
}

// ====== anim_error ====== //
fn anim_error() -> Diagnostic {
    Diagnostic::new(
        ErrorKind::UnknownCharacter,
        Span::point(Position::default()),
    )
}
