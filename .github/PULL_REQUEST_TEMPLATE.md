## Summary

<!-- Briefly describe what this PR changes and why. -->

## Related Issue

<!-- Closes #123 -->

## Checklist

- [ ] Commits follow [Conventional Commits](https://www.conventionalcommits.org/) (`feat`, `fix`, `perf`, `refactor`, `docs`, `test`, `chore`)
- [ ] `cargo fmt --all --check` passes
- [ ] `cargo clippy --all-targets -- -D warnings` passes
- [ ] `cargo test` passes (new unit/regression tests added where applicable)
- [ ] On Windows: `./scripts/build-win.ps1 -Test` compiles with zero MSVC `/W4` warnings and passes `SwiftNoteS_Tests.exe`
- [ ] If C-ABI (`swiftnote-ffi`) changed: updated `native/include/swiftnote_ffi.h`, `SnAbiLayout`, and bumped `SN_ABI_VERSION`
- [ ] Updated `CHANGELOG.md` under `[Unreleased]` if user-facing
