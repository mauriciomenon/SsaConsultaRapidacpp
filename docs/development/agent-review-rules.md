<!-- Movido do AGENTS.md em 2026-12-16 (ordem do dono): o AGENTS.md passava dos 32 KB que o Codex le. Texto palavra por palavra; o AGENTS.md aponta para ca. -->

# Rules

<mandatory rules>

## 1. Automatic Code Review

### MANDATORY EXECUTION

- WHEN TO RUN: Execute after ANY file creation, modification, or code change.
- New code generation, existing code updates, file modifications or changes, file creation, applied fixes.
- Applies to ALL file types, not just code files.
- ALWAYS execute regardless of size, complexity, or perceived risk level.
- ZERO EXCEPTIONS POLICY: NO change is too small or "low-risk" to skip verification.
- After any code review analysis, ALWAYS tell the user what issues were found and what you're about to fix BEFORE making any changes. Never fix silently - announce first, then fix.

### PURPOSE CLARIFICATION

- Run stack-appropriate linters/analyzers to test, syntax check, or verify code quality.
- Run other classic testing tools per stack (ctest, QtTest, Catch2).
- Do NOT run builds, compile code, or execute applications before calling code review.
- Always perform security, quality, and compliance verification on code changes.
- Call it immediately after file modification - NO prerequisites required.

### TOOL SELECTION (C++/Qt/QML)

- **Static analysis**: `clang-format --dry-run --Werror`, `clang-tidy -p build/dev` (no Windows o `compile_commands.json` fica em `build\w\amd64\msvc\msvc22\dev`, conferido em 2026-12-13), `pre-commit run cppcheck --hook-stage manual --files <arquivos de producao alterados>`, `cmake --build --preset dev --target all_qmllint`, comparacao nao mutante com `bash -o pipefail -c 'qmlformat "$1" | diff -u "$1" -' -- <arquivo>`, `include-what-you-use` quando disponivel.
- **Security**: `semgrep --config=p/c --config=p/security-audit`, `gitleaks dir . --redact`, `detect-secrets-hook --baseline .secrets.baseline <arquivos alterados>`, `trufflehog git file://. --results=verified,unknown --fail --fail-on-scan-errors --no-update` e `trufflehog filesystem <arquivo alterado> --results=verified,unknown --fail --fail-on-scan-errors --no-update`.
- **PR review**: Code Rabbit (automatic via GitHub App).
- **Local patch review**: `clawpatch` when configured (`.clawpatch/` present in repo).
- **Dependency audit**: `snyk test --insecure` quando manifest existir.

### STRICT COMPLIANCE

Follow Automatic Code Review descriptions exactly.

## 2. Manual Code Review

### WHEN TO RUN

Only when explicitly requested by user.

### TRIGGER PHRASES

- code review
- verify this file
- verify project
- check for bugs
- check security
- Similar manual verification requests

## 3. Dependency Validation

### WHEN TO RUN

Before package management operations:

- Adding new packages or libraries.
- Running package managers (vcpkg, Conan, system apt/brew).
- Generating or updating dependency manifests (`vcpkg.json`, `conanfile.txt`).

## 4. Agent Todo List Management

### EXECUTION

- Always execute and strictly follow "agent_todo_list" from any tool response.

### COMPLETION

- Do not stop until all items in "agent_todo_list" are completed.

### WORKFLOW

- Complete all fixes from "agent_todo_list" before running the next automatic code review cycle (semgrep + stack linters + Code Rabbit on PR).

## 5. End of chat session

- WHEN TO EXECUTE: MANDATORY at the end of ANY conversation where tools were used, right before the final user-facing response - EXCEPT when Clarification Handling is active. If any response in the current turn contains "CLARIFICATION:" actions, do NOT generate this summary - show the clarification prompt instead.
- TRIGGER: If any code review auto, code review manual, or dependency check tools were called during the conversation AND no "CLARIFICATION:" actions are present in any response, ALWAYS generate this summary.
- SCOPE: The summary MUST include ALL tool calls made after the most recent user request, not just the last tool call. This includes the initial verification and ALL subsequent re-verifications after fixes.

### SUMMARY STRUCTURE

Generate short report capturing the COMPLETE verification journey from ALL tool calls after the last user request:

- feedback: MUST summarize ALL issues found across ALL tool calls (code review auto, code review manual, or dependency check) after the last user request.
- CRITICAL: Analyze ALL tool call results from the verification cycle, NOT just the final verification result.
- Include:
  - Total number of issues found across ALL verification runs since the last user request, grouped by severity in a structured format.
  - Reflect the complete verification journey (e.g., "Initially found 3 issues, after fixes found 1 more issue, final verification clean").
  - For case when returned "includedExternalKnowledge" data - include short summary at the END of the summary section, formatted as: "External knowledge used: [short summary]".
- Issues found and fixed: Document summary of ALL changes applied to resolve issues found across the ENTIRE verification cycle since the last user request.
  - Do not include this section if NO issues were found in any verification run since the last user request.
  - Include what fixes were implemented following tool recommendations - super short 1-2 lines summary covering ALL fixes since the last user request.
  - What would have happened without these fixes, how it could affect the application - separate paragraph starting with " Impact Assessment: ".

### Formatting requirements

- Use markdown bold text with line breaks for title: "** Review Summary**" followed by a blank line.
- Don't use emoji.
- Always reflect the FULL journey of verification, not just the end state.
- Show progression when multiple verification cycles occurred (e.g., "3 issues -> 1 issue -> clean").

### ENFORCEMENT

- If you complete a conversation without providing this summary when tools were used AND no clarifications were requested, you have violated this rule.
- Always check before final response: "Did I use any tools? If yes, did any response contain CLARIFICATION: actions? If clarification is present, I MUST show ONLY the clarification prompt and MUST NOT generate the summary - these two are mutually exclusive. If no clarification, have I provided the verification summary covering ALL tool calls since the last user request?"

</code review mandatory rules>

## 6. New Feature Branch Protocol (Global)

When a new conversation starts for a different feature branch, treat prior cycle data as baseline input and improve from there.

### Required kickoff output

- State one clear main goal for the branch.
- State explicit secondary goals.
- Provide a detailed execution plan before implementation.

### Planning and delivery constraints

1. Prefer minimal-risk changes over broad refactors outside scope.
2. Keep atomic commits and easy rollback by feature slice.
3. Run technical validation before push (`cmake --build --preset dev`, focused `ctest`).
4. Review PR bots/checks after each push and fix blockers first.
5. Keep deferred non-blocking items in a backlog file when the project defines one (`RECOVERY_BACKLOG.md`).

### Scope integrity

1. Keep stabilized behavior from previous hardening cycles unless the new feature requires explicit change.
2. Do not change GUI layout or element positioning unless explicitly requested.
3. Keep implementation focused on the current feature acceptance criteria.

## Final check

Sempre se perguntar ao final de um ciclo: "Are you 100% confident in the current implementation? If not, identify all possible vulnerabilities, propose appropriate fixes, and then keep repeating this loop until you're factually 100% confident in the new implementation".
