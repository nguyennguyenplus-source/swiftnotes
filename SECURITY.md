# Security Policy

## Supported Versions

Security fixes are applied to the latest minor release on the `main` branch:

| Version | Supported |
| --- | --- |
| `0.7.x` | Yes |
| `< 0.7.0` | No |

## Reporting a Vulnerability

Please **do not** report security vulnerabilities through public GitHub issues.

Instead, report them privately via [GitHub Security Advisories](https://github.com/nguyennguyenplus-source/swiftnotes/security/advisories/new) on this repository.

Please include:
- A clear description of the vulnerability and affected component (e.g. `.swnote` ZIP parser, `.xopp` XML parser, PDF export, Win32 FFI boundary).
- Minimal steps or a sample file to reproduce the issue.
- Your Swift Note S version and OS version.

We aim to acknowledge reports within **72 hours** and publish a fix as promptly as possible.

## Local Safety Guarantees

- Swift Note S runs **100% offline** with zero telemetry, no network calls, and no cloud account requirements.
- `.swnote` and `settings.json` writes use an atomic `.tmp` -> `sync_all()` -> OS rename protocol to prevent corruption on crashes or power loss.
- Crash diagnostics (logs & optional minidumps) are stored strictly locally in `%LOCALAPPDATA%\SwiftNoteS\logs\`.
