# 🔐 Security policy

LuzLink opens a network connection between two PCs, so we take reports about it seriously.

## Supported versions

Only the latest release receives fixes.

## Reporting a vulnerability

**Please don't publish the details in an issue.** If the *Report a vulnerability* button is available under the repository's **Security** tab, use it. Otherwise open an issue titled `[Security] Please contact me`, **without any technical details**, and we will arrange a private way to talk.

Helpful in a report: the version, what an attacker needs (same LAN, an invite code, nothing), and what could happen.

## What LuzLink does to protect you

- AES-256-GCM encryption with keys agreed per session (ECDH P-256)
- A six-digit code both players can compare, and a key fingerprint inside invite codes
- Every incoming packet is bounds-checked before use

LuzLink connects you directly to the other player: **only play with people you trust.** It has not had an independent security audit.
