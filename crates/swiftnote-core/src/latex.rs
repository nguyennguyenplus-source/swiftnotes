//! Pure-Rust offline LaTeX math typesetter (`$...$` & `$$...$$`) with zero external dependencies.
//!
//! Converts inline and display LaTeX formulas inside `TextEntity` into publication-grade Unicode
//! mathematical notation (Cambria Math / Plus Jakarta Sans compatible across Direct2D, Cairo/Pango,
//! and searchable Vector PDF export) while preserving surrounding Vietnamese/English prose and
//! literal prices like `$100` untouched.

use std::collections::HashMap;
use std::sync::OnceLock;

/// Returns `true` if `text` contains at least one balanced `$...$` or `$$...$$` LaTeX math span
/// (ignoring escaped `\$` and bare currency prices like `$100` or `$25.50`).
#[must_use]
pub fn contains_latex_math(text: &str) -> bool {
    let bytes = text.as_bytes();
    let mut i = 0;
    while i < bytes.len() {
        if bytes[i] == b'\\' && i + 1 < bytes.len() && bytes[i + 1] == b'$' {
            i += 2;
            continue;
        }
        if bytes[i] == b'$' {
            let is_display = i + 1 < bytes.len() && bytes[i + 1] == b'$';
            let delim_len = if is_display { 2 } else { 1 };
            let start = i + delim_len;
            if let Some(end) = find_closing_delim(text, start, is_display) {
                let inner = &text[start..end];
                if !inner.trim().is_empty() && (is_display || !looks_like_currency_gap(inner)) {
                    return true;
                }
                i = end + delim_len;
                continue;
            }
        }
        i += 1;
    }
    false
}

/// Renders all balanced `$...$` and `$$...$$` LaTeX math spans inside `text` to clean Unicode
/// math notation while preserving non-math prose verbatim.
#[must_use]
pub fn render_latex_inline(text: &str) -> String {
    if !text.contains('$') {
        return text.to_string();
    }
    let bytes = text.as_bytes();
    let mut out = String::with_capacity(text.len());
    let mut i = 0;
    while i < bytes.len() {
        if bytes[i] == b'\\' && i + 1 < bytes.len() && bytes[i + 1] == b'$' {
            out.push('$');
            i += 2;
            continue;
        }
        if bytes[i] == b'$' {
            let is_display = i + 1 < bytes.len() && bytes[i + 1] == b'$';
            let delim_len = if is_display { 2 } else { 1 };
            let start = i + delim_len;
            if let Some(end) = find_closing_delim(text, start, is_display) {
                let inner = &text[start..end];
                if !inner.trim().is_empty() && (is_display || !looks_like_currency_gap(inner)) {
                    out.push_str(&convert_math_expr(inner.trim()));
                    i = end + delim_len;
                    continue;
                }
            }
        }
        if let Some(ch) = text[i..].chars().next() {
            out.push(ch);
            i += ch.len_utf8();
        } else {
            break;
        }
    }
    out
}

fn find_closing_delim(text: &str, from: usize, is_display: bool) -> Option<usize> {
    let bytes = text.as_bytes();
    let mut i = from;
    while i < bytes.len() {
        if bytes[i] == b'\\' && i + 1 < bytes.len() && bytes[i + 1] == b'$' {
            i += 2;
            continue;
        }
        if is_display {
            if i + 1 < bytes.len() && bytes[i] == b'$' && bytes[i + 1] == b'$' {
                return Some(i);
            }
        } else if bytes[i] == b'$' {
            return Some(i);
        }
        i += 1;
    }
    None
}

/// Heuristic to avoid mistakenly treating prose between two prices (`$10 and $20`) as math.
fn looks_like_currency_gap(inner: &str) -> bool {
    let trimmed = inner.trim();
    if trimmed.is_empty() {
        return true;
    }
    let first_is_digit = trimmed.chars().next().is_some_and(|c| c.is_ascii_digit());
    let has_math_signal = trimmed.contains('\\')
        || trimmed.contains('^')
        || trimmed.contains('_')
        || trimmed.contains('=')
        || trimmed.contains('+')
        || trimmed.contains('*')
        || trimmed.contains('/');
    first_is_digit && !has_math_signal && trimmed.contains(' ')
}

fn symbol_table() -> &'static HashMap<&'static str, &'static str> {
    static TABLE: OnceLock<HashMap<&'static str, &'static str>> = OnceLock::new();
    TABLE.get_or_init(|| {
        HashMap::from([
            // Lowercase Greek
            ("alpha", "α"),
            ("beta", "β"),
            ("gamma", "γ"),
            ("delta", "δ"),
            ("epsilon", "ε"),
            ("varepsilon", "ε"),
            ("zeta", "ζ"),
            ("eta", "η"),
            ("theta", "θ"),
            ("vartheta", "ϑ"),
            ("iota", "ι"),
            ("kappa", "κ"),
            ("lambda", "λ"),
            ("mu", "μ"),
            ("nu", "ν"),
            ("xi", "ξ"),
            ("pi", "π"),
            ("rho", "ρ"),
            ("sigma", "σ"),
            ("tau", "τ"),
            ("upsilon", "υ"),
            ("phi", "φ"),
            ("varphi", "φ"),
            ("chi", "χ"),
            ("psi", "ψ"),
            ("omega", "ω"),
            // Uppercase Greek
            ("Gamma", "Γ"),
            ("Delta", "Δ"),
            ("Theta", "Θ"),
            ("Lambda", "Λ"),
            ("Xi", "Ξ"),
            ("Pi", "Π"),
            ("Sigma", "Σ"),
            ("Upsilon", "Υ"),
            ("Phi", "Φ"),
            ("Psi", "Ψ"),
            ("Omega", "Ω"),
            // Calculus, Sets & Logic
            ("int", "∫"),
            ("iint", "∬"),
            ("iiint", "∭"),
            ("oint", "∮"),
            ("sum", "∑"),
            ("prod", "∏"),
            ("lim", "lim"),
            ("sin", "sin"),
            ("cos", "cos"),
            ("tan", "tan"),
            ("cot", "cot"),
            ("sec", "sec"),
            ("csc", "csc"),
            ("ln", "ln"),
            ("log", "log"),
            ("exp", "exp"),
            ("infty", "∞"),
            ("partial", "∂"),
            ("nabla", "∇"),
            ("forall", "∀"),
            ("exists", "∃"),
            ("nexists", "∄"),
            ("emptyset", "∅"),
            ("varnothing", "∅"),
            ("in", "∈"),
            ("notin", "∉"),
            ("ni", "∋"),
            ("subset", "⊂"),
            ("subseteq", "⊆"),
            ("supset", "⊃"),
            ("supseteq", "⊇"),
            ("cup", "∪"),
            ("cap", "∩"),
            ("setminus", "∖"),
            ("neg", "¬"),
            ("land", "∧"),
            ("lor", "∨"),
            // Relations & Operators
            ("le", "≤"),
            ("leq", "≤"),
            ("ge", "≥"),
            ("geq", "≥"),
            ("ne", "≠"),
            ("neq", "≠"),
            ("approx", "≈"),
            ("equiv", "≡"),
            ("sim", "∼"),
            ("simeq", "≃"),
            ("cong", "≅"),
            ("propto", "∝"),
            ("pm", "±"),
            ("mp", "∓"),
            ("times", "×"),
            ("cdot", "·"),
            ("div", "÷"),
            ("circ", "∘"),
            ("bullet", "•"),
            ("oplus", "⊕"),
            ("otimes", "⊗"),
            // Arrows & Geometry
            ("to", "→"),
            ("rightarrow", "→"),
            ("leftarrow", "←"),
            ("leftrightarrow", "↔"),
            ("Rightarrow", "⇒"),
            ("Leftarrow", "⇐"),
            ("Leftrightarrow", "⇔"),
            ("iff", "⇔"),
            ("implies", "⇒"),
            ("mapsto", "↦"),
            ("uparrow", "↑"),
            ("downarrow", "↓"),
            ("deg", "°"),
            ("degree", "°"),
            ("angle", "∠"),
            ("perp", "⊥"),
            ("parallel", "∥"),
            ("triangle", "△"),
            ("therefore", "∴"),
            ("because", "∵"),
            ("ldots", "…"),
            ("cdots", "⋯"),
            ("vdots", "⋮"),
            ("ddots", "⋱"),
            ("quad", "  "),
            ("qquad", "    "),
            (",", " "),
            (";", " "),
            (":", " "),
            ("!", ""),
            ("left", ""),
            ("right", ""),
        ])
    })
}

fn to_superscript_char(c: char) -> Option<char> {
    match c {
        '0' => Some('⁰'),
        '1' => Some('¹'),
        '2' => Some('²'),
        '3' => Some('³'),
        '4' => Some('⁴'),
        '5' => Some('⁵'),
        '6' => Some('⁶'),
        '7' => Some('⁷'),
        '8' => Some('⁸'),
        '9' => Some('⁹'),
        '+' => Some('⁺'),
        '-' => Some('⁻'),
        '=' => Some('⁼'),
        '(' => Some('⁽'),
        ')' => Some('⁾'),
        'a' => Some('ᵃ'),
        'b' => Some('ᵇ'),
        'c' => Some('ᶜ'),
        'd' => Some('ᵈ'),
        'e' => Some('ᵉ'),
        'f' => Some('ᶠ'),
        'g' => Some('ᵍ'),
        'h' => Some('ʰ'),
        'i' => Some('ⁱ'),
        'j' => Some('ʲ'),
        'k' => Some('ᵏ'),
        'l' => Some('ˡ'),
        'm' => Some('ᵐ'),
        'n' => Some('ⁿ'),
        'o' => Some('ᵒ'),
        'p' => Some('ᵖ'),
        'r' => Some('ʳ'),
        's' => Some('ˢ'),
        't' => Some('ᵗ'),
        'u' => Some('ᵘ'),
        'v' => Some('ᵛ'),
        'w' => Some('ʷ'),
        'x' => Some('ˣ'),
        'y' => Some('ʸ'),
        'z' => Some('ᶻ'),
        '⁰'
        | '¹'
        | '²'
        | '³'
        | '⁴'
        | '⁵'
        | '⁶'
        | '⁷'
        | '⁸'
        | '⁹'
        | '⁺'
        | '⁻'
        | '⁼'
        | '⁽'
        | '⁾'
        | 'ᵃ'..='ᶻ' => Some(c),
        _ => None,
    }
}

fn to_subscript_char(c: char) -> Option<char> {
    match c {
        '0' => Some('₀'),
        '1' => Some('₁'),
        '2' => Some('₂'),
        '3' => Some('₃'),
        '4' => Some('₄'),
        '5' => Some('₅'),
        '6' => Some('₆'),
        '7' => Some('₇'),
        '8' => Some('₈'),
        '9' => Some('₉'),
        '+' => Some('₊'),
        '-' => Some('₋'),
        '=' => Some('₌'),
        '(' => Some('₍'),
        ')' => Some('₎'),
        'a' => Some('ₐ'),
        'e' => Some('ₑ'),
        'h' => Some('ₕ'),
        'i' => Some('ᵢ'),
        'j' => Some('ⱼ'),
        'k' => Some('ₖ'),
        'l' => Some('ₗ'),
        'm' => Some('ₘ'),
        'n' => Some('ₙ'),
        'o' => Some('ₒ'),
        'p' => Some('ₚ'),
        'r' => Some('ᵣ'),
        's' => Some('ₛ'),
        't' => Some('ₜ'),
        'u' => Some('ᵤ'),
        'v' => Some('ᵥ'),
        'x' => Some('ₓ'),
        _ => None,
    }
}

fn map_blackboard_bold(s: &str) -> String {
    s.chars()
        .map(|c| match c {
            'R' => 'ℝ',
            'N' => 'ℕ',
            'Z' => 'ℤ',
            'Q' => 'ℚ',
            'C' => 'ℂ',
            'H' => 'ℍ',
            'P' => 'ℙ',
            'E' => '𝔼',
            other => other,
        })
        .collect()
}

fn parse_group_or_token(s: &str, pos: &mut usize) -> String {
    let bytes = s.as_bytes();
    while *pos < bytes.len() && bytes[*pos].is_ascii_whitespace() {
        *pos += 1;
    }
    if *pos >= bytes.len() {
        return String::new();
    }
    if bytes[*pos] == b'{' {
        *pos += 1;
        let start = *pos;
        let mut depth = 1usize;
        while *pos < bytes.len() && depth > 0 {
            match bytes[*pos] {
                b'{' => depth += 1,
                b'}' => depth -= 1,
                _ => {}
            }
            if depth > 0 {
                *pos += 1;
            }
        }
        let inner = &s[start..*pos];
        if *pos < bytes.len() && bytes[*pos] == b'}' {
            *pos += 1;
        }
        return inner.to_string();
    }
    if bytes[*pos] == b'\\' {
        let start = *pos;
        *pos += 1;
        while *pos < bytes.len() && bytes[*pos].is_ascii_alphabetic() {
            *pos += 1;
        }
        return s[start..*pos].to_string();
    }
    if let Some(ch) = s[*pos..].chars().next() {
        *pos += ch.len_utf8();
        return ch.to_string();
    }
    String::new()
}

fn parse_optional_bracket(s: &str, pos: &mut usize) -> Option<String> {
    let bytes = s.as_bytes();
    let mut scan = *pos;
    while scan < bytes.len() && bytes[scan].is_ascii_whitespace() {
        scan += 1;
    }
    if scan >= bytes.len() || bytes[scan] != b'[' {
        return None;
    }
    scan += 1;
    let start = scan;
    let mut depth = 1usize;
    while scan < bytes.len() && depth > 0 {
        match bytes[scan] {
            b'[' => depth += 1,
            b']' => depth -= 1,
            _ => {}
        }
        if depth > 0 {
            scan += 1;
        }
    }
    let inner = s[start..scan].to_string();
    if scan < bytes.len() && bytes[scan] == b']' {
        scan += 1;
    }
    *pos = scan;
    Some(inner)
}

fn needs_parens_in_frac(expr: &str) -> bool {
    expr.chars().count() > 1
        && (expr.contains('+')
            || expr.contains('-')
            || expr.contains(' ')
            || expr.contains('·')
            || expr.contains('×'))
}

fn apply_script(raw: &str, is_super: bool) -> String {
    let rendered = convert_math_expr(raw);
    let mut mapped = String::with_capacity(rendered.len());
    let mut all_ok = !rendered.is_empty();
    for ch in rendered.chars() {
        if ch.is_whitespace() {
            continue;
        }
        let converted = if is_super {
            to_superscript_char(ch)
        } else {
            to_subscript_char(ch)
        };
        if let Some(m) = converted {
            mapped.push(m);
        } else {
            all_ok = false;
            break;
        }
    }
    if all_ok {
        mapped
    } else if is_super {
        format!("^({rendered})")
    } else {
        format!("_({rendered})")
    }
}

/// Converts a raw LaTeX math body (without outer `$` delimiters) into clean Unicode math text.
#[must_use]
pub fn convert_math_expr(expr: &str) -> String {
    let syms = symbol_table();
    let bytes = expr.as_bytes();
    let mut out = String::with_capacity(expr.len());
    let mut i = 0;

    while i < bytes.len() {
        match bytes[i] {
            b'\\' => {
                i += 1;
                if i >= bytes.len() {
                    break;
                }
                if !bytes[i].is_ascii_alphabetic() {
                    let sym_ch = &expr[i..i + 1];
                    i += 1;
                    if let Some(rep) = syms.get(sym_ch) {
                        out.push_str(rep);
                    } else {
                        out.push_str(sym_ch);
                    }
                    continue;
                }
                let start = i;
                while i < bytes.len() && bytes[i].is_ascii_alphabetic() {
                    i += 1;
                }
                let cmd = &expr[start..i];
                match cmd {
                    "frac" | "dfrac" | "tfrac" => {
                        let num = convert_math_expr(&parse_group_or_token(expr, &mut i));
                        let den = convert_math_expr(&parse_group_or_token(expr, &mut i));
                        let num_s = if needs_parens_in_frac(&num) {
                            format!("({num})")
                        } else {
                            num
                        };
                        let den_s = if needs_parens_in_frac(&den) {
                            format!("({den})")
                        } else {
                            den
                        };
                        out.push_str(&format!("{num_s}⁄{den_s}"));
                    }
                    "sqrt" => {
                        let root = parse_optional_bracket(expr, &mut i);
                        let body = convert_math_expr(&parse_group_or_token(expr, &mut i));
                        if let Some(r) = root {
                            out.push_str(&apply_script(&r, true));
                        }
                        if body.chars().count() <= 1 {
                            out.push('√');
                            out.push_str(&body);
                        } else {
                            out.push_str(&format!("√({body})"));
                        }
                    }
                    "vec" => {
                        let inner = convert_math_expr(&parse_group_or_token(expr, &mut i));
                        out.push_str(&inner);
                        out.push('\u{20D7}');
                    }
                    "hat" => {
                        let inner = convert_math_expr(&parse_group_or_token(expr, &mut i));
                        out.push_str(&inner);
                        out.push('\u{0302}');
                    }
                    "bar" | "overline" => {
                        let inner = convert_math_expr(&parse_group_or_token(expr, &mut i));
                        out.push_str(&inner);
                        out.push('\u{0304}');
                    }
                    "dot" => {
                        let inner = convert_math_expr(&parse_group_or_token(expr, &mut i));
                        out.push_str(&inner);
                        out.push('\u{0307}');
                    }
                    "mathbb" => {
                        let inner = parse_group_or_token(expr, &mut i);
                        out.push_str(&map_blackboard_bold(&inner));
                    }
                    "text" | "mathrm" | "mathbf" | "mathit" => {
                        let inner = parse_group_or_token(expr, &mut i);
                        out.push_str(&inner);
                    }
                    _ => {
                        if let Some(rep) = syms.get(cmd) {
                            out.push_str(rep);
                        } else {
                            out.push_str(cmd);
                        }
                    }
                }
            }
            b'^' => {
                i += 1;
                let arg = parse_group_or_token(expr, &mut i);
                out.push_str(&apply_script(&arg, true));
            }
            b'_' => {
                i += 1;
                let arg = parse_group_or_token(expr, &mut i);
                out.push_str(&apply_script(&arg, false));
            }
            b'{' | b'}' => {
                i += 1;
            }
            _ => {
                if let Some(ch) = expr[i..].chars().next() {
                    out.push(ch);
                    i += ch.len_utf8();
                } else {
                    break;
                }
            }
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn renders_gaussian_integral_and_quadratic_formula() {
        let g = render_latex_inline(r"$$\int_0^\infty e^{-x^2} dx = \frac{\sqrt{\pi}}{2}$$");
        assert!(g.contains("∫₀"), "got: {g}");
        assert!(g.contains("∞"), "got: {g}");
        assert!(g.contains("e⁻ˣ²"), "got: {g}");
        assert!(g.contains("√π⁄2"), "got: {g}");

        let q = render_latex_inline(r"$x = \frac{-b \pm \sqrt{b^2 - 4ac}}{2a}$");
        assert!(q.contains("±"), "got: {q}");
        assert!(q.contains("√(b² - 4ac)"), "got: {q}");
    }

    #[test]
    fn preserves_vietnamese_prose_and_currency_amounts() {
        let mixed = render_latex_inline(r"Với $\forall x \in \mathbb{R}$, ta có $x^2 \ge 0$.");
        assert_eq!(mixed, "Với ∀ x ∈ ℝ, ta có x² ≥ 0.");

        let price = render_latex_inline("Giá sách là $10 và $25 hôm nay.");
        assert_eq!(price, "Giá sách là $10 và $25 hôm nay.");
        assert!(!contains_latex_math("Giá sách là $10 và $25 hôm nay."));
    }
}
