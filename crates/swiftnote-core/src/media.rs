//! Lossless clipboard image normalization (`CF_DIB` alpha=0 repair) and `ImageEntity` model.

use serde::{Deserialize, Deserializer, Serialize, Serializer};

use crate::Rect;

/// Unique identifier for an embedded image within a page.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord, Serialize, Deserialize)]
pub struct ImageId(pub u64);

fn default_one_f32() -> f32 {
    1.0
}

/// Embedded lossless PNG image entity inside a page's `PictureLayer`.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct ImageEntity {
    pub id: ImageId,
    pub x: f64,
    pub y: f64,
    pub width: f64,
    pub height: f64,
    #[serde(default)]
    pub rotation_rad: f64,
    pub pixel_w: u32,
    pub pixel_h: u32,
    /// When true (e.g. imported PDF background page), image renders behind ink and cannot be
    /// accidentally selected, dragged, or deleted via Lasso / canvas clicks.
    #[serde(default)]
    pub locked: bool,
    /// Non-destructive normalized source crop rect `[0.0 .. 1.0]`.
    #[serde(default)]
    pub crop_left: f32,
    #[serde(default)]
    pub crop_top: f32,
    #[serde(default = "default_one_f32")]
    pub crop_right: f32,
    #[serde(default = "default_one_f32")]
    pub crop_bottom: f32,
    #[serde(serialize_with = "ser_b64", deserialize_with = "de_b64")]
    pub png_bytes: Vec<u8>,
}

impl ImageEntity {
    #[must_use]
    pub fn bounds(&self) -> Rect {
        Rect::from_xywh(self.x, self.y, self.width.max(1.0), self.height.max(1.0))
    }

    /// Sets normalized non-destructive crop bounds, clamping safely to at least 5% extent.
    pub fn set_crop(&mut self, left: f32, top: f32, right: f32, bottom: f32) {
        let l = left.clamp(0.0, 0.94);
        let t = top.clamp(0.0, 0.94);
        let r = right.clamp(l + 0.05, 1.0);
        let b = bottom.clamp(t + 0.05, 1.0);
        self.crop_left = l;
        self.crop_top = t;
        self.crop_right = r;
        self.crop_bottom = b;
    }

    /// Returns true if the image has an active non-destructive crop.
    #[must_use]
    pub fn is_cropped(&self) -> bool {
        self.crop_left > 0.001
            || self.crop_top > 0.001
            || self.crop_right < 0.999
            || self.crop_bottom < 0.999
    }
}

/// Repairs Windows' notorious `CF_DIB`/`CF_DIBV5` 32-bit clipboard bug where screenshot/browser
/// images arrive with `alpha == 0` on every pixel (rendering completely invisible), while
/// preserving genuine transparency on true RGBA images.
///
/// Returns `true` if all-zero alpha was detected and repaired to `0xFF`.
pub fn normalize_clipboard_rgba(rgba: &mut [u8]) -> bool {
    if rgba.len() < 4 || !rgba.len().is_multiple_of(4) {
        return false;
    }
    let mut any_rgb = false;
    let mut any_alpha = false;
    for px in rgba.as_chunks::<4>().0 {
        if px[3] != 0 {
            any_alpha = true;
            break;
        }
        if px[0] != 0 || px[1] != 0 || px[2] != 0 {
            any_rgb = true;
        }
    }
    if !any_alpha && any_rgb {
        for px in rgba.as_chunks_mut::<4>().0 {
            px[3] = 255;
        }
        return true;
    }
    false
}

const B64_TABLE: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

pub fn encode_base64(input: &[u8]) -> String {
    let mut out = String::with_capacity(input.len().div_ceil(3) * 4);
    for chunk in input.chunks(3) {
        let b0 = u32::from(chunk[0]);
        let b1 = if chunk.len() > 1 {
            u32::from(chunk[1])
        } else {
            0
        };
        let b2 = if chunk.len() > 2 {
            u32::from(chunk[2])
        } else {
            0
        };
        let triple = (b0 << 16) | (b1 << 8) | b2;
        out.push(B64_TABLE[((triple >> 18) & 0x3F) as usize] as char);
        out.push(B64_TABLE[((triple >> 12) & 0x3F) as usize] as char);
        if chunk.len() > 1 {
            out.push(B64_TABLE[((triple >> 6) & 0x3F) as usize] as char);
        } else {
            out.push('=');
        }
        if chunk.len() > 2 {
            out.push(B64_TABLE[(triple & 0x3F) as usize] as char);
        } else {
            out.push('=');
        }
    }
    out
}

fn b64_val(b: u8) -> Option<u32> {
    match b {
        b'A'..=b'Z' => Some(u32::from(b - b'A')),
        b'a'..=b'z' => Some(u32::from(b - b'a') + 26),
        b'0'..=b'9' => Some(u32::from(b - b'0') + 52),
        b'+' => Some(62),
        b'/' => Some(63),
        _ => None,
    }
}

pub fn decode_base64(s: &str) -> Result<Vec<u8>, &'static str> {
    let bytes: Vec<u8> = s.bytes().filter(|b| !b.is_ascii_whitespace()).collect();
    if !bytes.len().is_multiple_of(4) {
        return Err("invalid base64 length");
    }
    let mut out = Vec::with_capacity((bytes.len() / 4) * 3);
    for chunk in bytes.as_chunks::<4>().0 {
        let v0 = b64_val(chunk[0]).ok_or("invalid base64 char")?;
        let v1 = b64_val(chunk[1]).ok_or("invalid base64 char")?;
        out.push(((v0 << 2) | (v1 >> 4)) as u8);
        if chunk[2] != b'=' {
            let v2 = b64_val(chunk[2]).ok_or("invalid base64 char")?;
            out.push((((v1 & 0x0F) << 4) | (v2 >> 2)) as u8);
            if chunk[3] != b'=' {
                let v3 = b64_val(chunk[3]).ok_or("invalid base64 char")?;
                out.push((((v2 & 0x03) << 6) | v3) as u8);
            }
        }
    }
    Ok(out)
}

fn ser_b64<S: Serializer>(bytes: &[u8], serializer: S) -> Result<S::Ok, S::Error> {
    serializer.serialize_str(&encode_base64(bytes))
}

fn de_b64<'de, D: Deserializer<'de>>(deserializer: D) -> Result<Vec<u8>, D::Error> {
    let s = String::deserialize(deserializer)?;
    decode_base64(&s).map_err(serde::de::Error::custom)
}

#[cfg(test)]
#[allow(clippy::unwrap_used, clippy::expect_used)]
mod tests {
    use super::*;

    #[test]
    fn repairs_windows_cf_dib_all_zero_alpha_without_touching_true_rgba() {
        // Case 1: CF_DIB bug (RGB present, all alpha = 0)
        let mut dib = vec![200, 100, 50, 0, 10, 20, 30, 0];
        assert!(normalize_clipboard_rgba(&mut dib));
        assert_eq!(dib[3], 255);
        assert_eq!(dib[7], 255);

        // Case 2: Genuine transparent PNG (pixel 0 transparent, pixel 1 opaque)
        let mut real_png = vec![0, 0, 0, 0, 120, 180, 240, 255];
        assert!(!normalize_clipboard_rgba(&mut real_png));
        assert_eq!(real_png[3], 0);
        assert_eq!(real_png[7], 255);
    }

    #[test]
    fn base64_roundtrip_is_bit_exact() {
        let sample: Vec<u8> = (0u8..=255u8).collect();
        let enc = encode_base64(&sample);
        let dec = decode_base64(&enc).unwrap();
        assert_eq!(dec, sample);
    }
}
