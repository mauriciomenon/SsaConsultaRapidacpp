# ADR 0005: GitHub Actions First

## Status

Historical initial decision. The operational state changed over time, and the
two readings below are both recorded because the current one was not rechecked:

- July 2026: GitLab CI was the primary available CI, Bitbucket Pipelines the
  quota-limited mirror, and GitHub Actions was unavailable (the `gh` account
  returned HTTP 403).
- November 2026: `origin` publishes to GitLab and GitHub, Bitbucket is outside
  the flow (`AGENTS.md`), and the GitHub workflows `ci` and `codeql` ran green
  through `64d5714` (`ROUND_STATUS.md`, 2026-11-03). On 2026-11-07 the `gh` CLI
  token was invalid, so the current GitHub state is NOT verified (owner action:
  `gh auth refresh -h github.com`).

See [`ROUND_STATUS.md`](../../ROUND_STATUS.md) for the dated operational state.

Original Status text, kept unchanged: "Historical initial decision. GitLab CI is
now the primary available CI and Bitbucket Pipelines is the quota-limited mirror
validation. GitHub Actions is currently unavailable because the `gh` remote
account returns HTTP 403. See ROUND_STATUS.md for the dated operational state."

## Decision

The first CI implementation uses GitHub Actions.

## Rationale

The new repository starts clean and needs fast validation for CMake, Qt, tests, lint, and
packaging. CircleCI can be added later if the project needs it.

## Consequences

- macOS is the first production-like CI platform.
- Linux is used for portability checks.
- Windows remains planned after the first stable bundle.
