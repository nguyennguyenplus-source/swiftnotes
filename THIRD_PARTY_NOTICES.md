# Third-Party Notices & Open-Source Licenses

**Swift Note S (`SNS`)** is licensed under the **PolyForm Noncommercial License 1.0.0** (see [LICENSE](LICENSE)).

Swift Note S incorporates the following third-party open-source assets and libraries under their respective licenses:

---

## 1. Plus Jakarta Sans (Typography)

- **Source:** https://github.com/tokotype/PlusJakartaSans
- **Copyright:** Copyright 2020 The Plus Jakarta Sans Project Authors
- **License:** SIL Open Font License, Version 1.1 (`SIL OFL 1.1`)
- **Full License Text:** Bundled at `fonts/OFL.txt` (`native/assets/fonts/OFL.txt`).

---

## 2. Patrick Hand (Vietnamese Handwriting Typography)

- **Source:** https://github.com/google/fonts/tree/main/ofl/patrickhand
- **Copyright:** Copyright (c) 2010-2012 Patrick Wagesreiter (mail@patrickwagesreiter.at)
- **License:** SIL Open Font License, Version 1.1 (`SIL OFL 1.1`)
- **Full License Text:** Bundled at `fonts/OFL-PatrickHand.txt` (`native/assets/fonts/OFL-PatrickHand.txt`).

---

## 3. Microsoft Fluent System Icons (Vector UI Icons)

- **Source:** https://github.com/microsoft/fluentui-system-icons
- **Copyright:** Copyright (c) 2020 Microsoft Corporation
- **License:** MIT License

```text
MIT License

Copyright (c) 2020 Microsoft Corporation

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

---

## 4. Rust Core Dependencies

All Rust dependencies used in `swiftnote-core`, `swiftnote-render`, and `swiftnote-ffi` are permissively licensed:

| Crate | License | Purpose |
| :--- | :--- | :--- |
| `serde`, `serde_json` | MIT OR Apache-2.0 | Document & settings serialization |
| `flate2` | MIT OR Apache-2.0 | Zlib/GZip/Flate compression (PNG, PDF, `.xopp`, `.swnote`) |
| `zip` | MIT | Standard `.swnote` ZIP container reader/writer |
| `sha2` | MIT OR Apache-2.0 | Content-addressed asset deduplication (`assets/pdf/<sha256>.pdf`) |
| `lopdf` | MIT | Lossless vector-overlay PDF export preserving searchable PDF text |
| `png` | MIT OR Apache-2.0 | Lossless PNG encoding/decoding & `swNK` chunk handling |
| `rstar` | MIT OR Apache-2.0 | R-Tree spatial index for O(log N) stroke hit-testing & culling |
| `tiny-skia` | BSD-3-Clause | Software stroke/tile rasterizer for PNG export & cross-platform fallback |
| `rayon` | MIT OR Apache-2.0 | Parallel tile rasterization |
| `thiserror`, `anyhow` | MIT OR Apache-2.0 | Structured error handling |
| `tracing`, `tracing-subscriber` | MIT | Diagnostic logging |
