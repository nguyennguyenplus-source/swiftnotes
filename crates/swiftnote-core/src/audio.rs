//! Audio Sync-to-Ink core models & pure-Rust PCM16 WAV encoder/parser (`v0.9.2`).
//!
//! Audio clips are embedded cleanly inside `.swnote` ZIP containers (`assets/audio/<sha256>.wav`),
//! automatically inheriting Per-Shard E2EE when the notebook is encrypted, and linked to strokes
//! via creation timestamps (`StrokeAudioLink`) for real-time playback highlight.

use std::sync::Arc;

use serde::{Deserialize, Serialize};

use crate::{PageId, StrokeId};

/// An embedded lecture/voice audio clip attached to a notebook.
#[derive(Debug, Clone)]
pub struct AudioClip {
    pub id: String,
    pub label: String,
    pub sha256: String,
    pub started_at_ms: u64,
    pub duration_ms: u64,
    pub wav_bytes: Arc<[u8]>,
}

/// Associates a committed stroke with a specific timestamp inside an `AudioClip`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct StrokeAudioLink {
    pub page_id: PageId,
    pub stroke_id: StrokeId,
    pub clip_id: String,
    /// Offset in milliseconds from the beginning of `clip_id` when the stroke was written.
    pub offset_ms: u64,
}

/// Encodes mono or stereo 16-bit signed PCM samples into a standard RIFF/WAVE container.
#[must_use]
pub fn build_wav_pcm16(sample_rate: u32, channels: u16, samples: &[i16]) -> Vec<u8> {
    let ch = channels.max(1);
    let sr = sample_rate.max(8_000);
    let byte_rate = sr.saturating_mul(u32::from(ch)).saturating_mul(2);
    let block_align = ch.saturating_mul(2);
    let data_bytes = (samples.len().saturating_mul(2)).min(u32::MAX as usize - 44) as u32;
    let riff_size = 36u32.saturating_add(data_bytes);

    let mut out = Vec::with_capacity(44 + data_bytes as usize);
    out.extend_from_slice(b"RIFF");
    out.extend_from_slice(&riff_size.to_le_bytes());
    out.extend_from_slice(b"WAVE");
    out.extend_from_slice(b"fmt ");
    out.extend_from_slice(&16u32.to_le_bytes());
    out.extend_from_slice(&1u16.to_le_bytes()); // PCM
    out.extend_from_slice(&ch.to_le_bytes());
    out.extend_from_slice(&sr.to_le_bytes());
    out.extend_from_slice(&byte_rate.to_le_bytes());
    out.extend_from_slice(&block_align.to_le_bytes());
    out.extend_from_slice(&16u16.to_le_bytes()); // bits per sample
    out.extend_from_slice(b"data");
    out.extend_from_slice(&data_bytes.to_le_bytes());
    for &s in samples.iter().take((data_bytes / 2) as usize) {
        out.extend_from_slice(&s.to_le_bytes());
    }
    out
}

/// Parses the duration in milliseconds from a RIFF/WAVE header (returns `0` if invalid).
#[must_use]
pub fn parse_wav_duration_ms(wav_bytes: &[u8]) -> u64 {
    if wav_bytes.len() < 44 || &wav_bytes[0..4] != b"RIFF" || &wav_bytes[8..12] != b"WAVE" {
        return 0;
    }
    let mut byte_rate: u32 = 0;
    let mut data_size: u32 = 0;
    let mut pos = 12usize;
    while pos + 8 <= wav_bytes.len() {
        let id = &wav_bytes[pos..pos + 4];
        let chunk_sz = u32::from_le_bytes([
            wav_bytes[pos + 4],
            wav_bytes[pos + 5],
            wav_bytes[pos + 6],
            wav_bytes[pos + 7],
        ]);
        let body_start = pos + 8;
        let body_end = body_start.saturating_add(chunk_sz as usize);
        if id == b"fmt " && body_start + 12 <= wav_bytes.len() {
            byte_rate = u32::from_le_bytes([
                wav_bytes[body_start + 8],
                wav_bytes[body_start + 9],
                wav_bytes[body_start + 10],
                wav_bytes[body_start + 11],
            ]);
        } else if id == b"data" {
            let avail = wav_bytes.len().saturating_sub(body_start) as u32;
            data_size = chunk_sz.min(avail);
            break;
        }
        pos = body_end.saturating_add((chunk_sz as usize) & 1);
    }
    if byte_rate == 0 {
        return 0;
    }
    u64::from(data_size).saturating_mul(1000) / u64::from(byte_rate)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn wav_pcm16_roundtrips_exact_duration() {
        // 1.5 seconds @ 16 kHz mono = 24,000 samples
        let samples = vec![0i16; 24_000];
        let wav = build_wav_pcm16(16_000, 1, &samples);
        assert_eq!(wav.len(), 44 + 48_000);
        assert_eq!(parse_wav_duration_ms(&wav), 1500);
    }
}
