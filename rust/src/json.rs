// SPDX-License-Identifier: GPL-3.0-or-later
//! JSON as strangers write it. A value of the wrong type counts as missing instead of spoiling
//! the whole document, because plugins and their manifests get types wrong all the time.

use serde_json::Value;

pub type Object = serde_json::Map<String, Value>;

/// Reads a document, including the slips that common parsers let pass.
pub fn parse(text: &[u8]) -> Result<Value, String> {
    serde_json::from_slice(text).or_else(|error| repair(text).and_then(|repaired| serde_json::from_slice(&repaired).ok()).ok_or_else(|| error.to_string()))
}

/// The object in @p text, or an empty one.
pub fn parse_object(text: &[u8]) -> Object {
    match parse(text) {
        Ok(Value::Object(object)) => object,
        _ => Object::new(),
    }
}

pub fn write(object: &Object) -> String {
    // Cannot fail: all keys are strings, and there is no writer that could.
    serde_json::to_string(object).unwrap_or_default()
}

/// For files that people may want to read.
pub fn write_pretty(object: &Object) -> Vec<u8> {
    let mut text = serde_json::to_vec_pretty(object).unwrap_or_default();
    text.push(b'\n');
    text
}

/// Rewrites what is wrong inside of strings: raw control characters, unknown escapes, and halves
/// of surrogate pairs, which JavaScript produces when it cuts a text in the middle of an emoji.
fn repair(text: &[u8]) -> Option<Vec<u8>> {
    fn unit(text: &[u8]) -> Option<u16> {
        let digits = std::str::from_utf8(text.get(..4)?).ok()?;
        u16::from_str_radix(digits, 16).ok()
    }
    let mut out = Vec::with_capacity(text.len() + 16);
    let mut inside = false;
    let mut rest = text;
    while let Some((&byte, tail)) = rest.split_first() {
        rest = tail;
        if !inside || byte == b'"' {
            inside ^= byte == b'"';
            out.push(byte);
        } else if byte < 0x20 {
            out.extend(format!("\\u{byte:04x}").bytes());
        } else if byte != b'\\' {
            out.push(byte);
        } else {
            let (&kind, tail) = rest.split_first()?;
            rest = tail;
            match kind {
                b'"' | b'\\' | b'/' | b'b' | b'f' | b'n' | b'r' | b't' => out.extend([b'\\', kind]),
                b'u' => {
                    let first = unit(rest)?;
                    let second = rest.get(4..6).filter(|next| next == b"\\u").and(rest.get(6..)).and_then(unit);
                    let length = match (first, second) {
                        (0xd800..=0xdbff, Some(0xdc00..=0xdfff)) => 10,
                        (0xd800..=0xdfff, _) => {
                            out.extend(b"\\ufffd");
                            rest = rest.get(4..)?;
                            continue;
                        }
                        _ => 4,
                    };
                    out.extend(b"\\u");
                    out.extend(rest.get(..length)?);
                    rest = rest.get(length..)?;
                }
                other => out.push(other),
            }
        }
    }
    Some(out)
}

/// Access to members that may be missing or of another type.
pub trait Lenient {
    fn member(&self, key: &str) -> Option<&Value>;

    fn text(&self, key: &str) -> Option<&str> {
        self.member(key)?.as_str()
    }
    fn string(&self, key: &str) -> String {
        self.text(key).unwrap_or_default().to_owned()
    }
    fn flag(&self, key: &str) -> Option<bool> {
        self.member(key)?.as_bool()
    }
    fn int(&self, key: &str) -> Option<i32> {
        int(self.member(key)?)
    }
    fn object(&self, key: &str) -> Option<&Object> {
        self.member(key)?.as_object()
    }
    fn list(&self, key: &str) -> &[Value] {
        self.member(key).and_then(Value::as_array).map_or(&[], Vec::as_slice)
    }
}

impl Lenient for Object {
    fn member(&self, key: &str) -> Option<&Value> {
        self.get(key)
    }
}

impl Lenient for Value {
    fn member(&self, key: &str) -> Option<&Value> {
        self.get(key)
    }
}

/// Whole numbers are also accepted when written as 2.0.
pub fn int(value: &Value) -> Option<i32> {
    let number = value.as_f64()?;
    (number.fract() == 0.0 && (f64::from(i32::MIN)..=f64::from(i32::MAX)).contains(&number)).then_some(number as i32)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn wrong_types_count_as_missing() {
        let value = parse_object(br#"{"a": 2.0, "b": 2.5, "c": "2", "d": 1e12, "e": null}"#);
        assert_eq!(value.int("a"), Some(2));
        for key in ["b", "c", "d", "e", "f"] {
            assert_eq!(value.int(key), None, "{key}");
        }
        assert_eq!(value.string("c"), "2");
        assert_eq!(value.string("a"), "");
        assert!(value.list("a").is_empty());
    }

    #[test]
    fn slips_inside_strings_are_forgiven() {
        let title = |text: &str| parse_object(text.as_bytes()).string("t");
        assert_eq!(title(r#"{"t": "half \ud83d"}"#), "half \u{fffd}");
        assert_eq!(title(r#"{"t": "\ud83dx \ude00"}"#), "\u{fffd}x \u{fffd}");
        assert_eq!(title(r#"{"t": "\ud83d and \ud83d\ude00 \"\\"}"#), "\u{fffd} and 😀 \"\\");
        assert_eq!(title("{\"t\": \"a\tb\"}"), "a\tb");
        assert_eq!(title(r#"{"t": "\q"}"#), "q");
    }

    #[test]
    fn everything_else_is_an_error() {
        for text in ["", "{", r#"{"t": "\u12"#, r#"{"t": "\"#, "{\"t\": 1} x", "{\"t\": \"\\"] {
            assert!(parse(text.as_bytes()).is_err(), "{text}");
        }
        assert!(parse(b"{\"t\": \"\xff\"}").is_err());
    }

    #[test]
    fn keeps_every_number() {
        let mut bits: u64 = 0x9e37_79b9_7f4a_7c15;
        for _ in 0..20_000 {
            bits ^= bits << 13;
            bits ^= bits >> 7;
            bits ^= bits << 17;
            // Any number at all, and one as they come from scripts, such as 0.1 + 0.2
            for number in [f64::from_bits(bits), bits as f64 / u64::MAX as f64].into_iter().filter(|number| number.is_finite()) {
                let mut object = Object::new();
                object.insert("n".into(), number.into());
                for _ in 0..3 {
                    object = parse_object(write(&object).as_bytes());
                }
                assert_eq!(object.get("n").and_then(Value::as_f64).map(f64::to_bits), Some(number.to_bits()));
            }
        }
    }
}
