#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# ///
"""Fails on personal data in files or in commit identities (owner 2026-11-15 publish rule, CI order 2026-12-14).

Files: a path with a user name (C:\\Users\\<name>, /home/<name>, /Users/<name>, /mnt/<drive>/Users/<name>), an e-mail
that is not a GitHub noreply or example address, or a default Windows machine name (DESKTOP-/LAPTOP- and 7 characters).
Placeholders such as <user>, $USER, %USERNAME% or a one-letter name never match, nor the user part of a URL
(https://someone@host); a line of a test file (under tests/, or named tst_*) that carries the text
"personal-data: example" holds fictional data on purpose (a test input) and is skipped. Identities: author and committer e-mails must be GitHub
noreply addresses of a person (no [bot]); GitHub's own noreply@github.com is accepted as committer (merges made on the
web). Findings print masked, so the log does not spread the data again.
Limits: --identity reads git config and environment (git var), not "git commit --author"; CI checks the commits
themselves. Binary files are not read (UTF-16 text with a byte order mark is).

Usage:
  personal_data.py [--identity] [FILE ...]     files given (pre-commit) and, with --identity, the next commit's identity
  personal_data.py --tree                      every tracked file of HEAD (CI)
  personal_data.py --commits <base>..<head>    author and committer e-mails of a commit range (CI)
  personal_data.py --self-test
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

BINARY_PROBE_BYTES = 8192
MIN_USER_NAME = 2  # C:/Users/x in a test is a placeholder
EXAMPLE_MARKER = "personal-data: example"  # a line with this text holds fictional data on purpose (test inputs)
NOREPLY_SUFFIX = "@users.noreply.github.com"
GITHUB_WEB_COMMITTER = "noreply@github.com"
# Generic words that stand for "some user" in docs; a real user name outside this list is a finding.
GENERIC_USERS = frozenset(
    {
        "user",
        "username",
        "users",
        "public",
        "default",
        "runner",
        "runneradmin",
        "shared",
        "example",
        "name",
        "me",
        "you",
        "someone",
        "admin",
        "administrator",
        "test",
        "dev",
        "guest",
        "all",
        "yourname",
        "your_name",
        # service accounts of container images and cloud machines, not persons
        "node",
        "ubuntu",
        "vscode",
        "codespace",
        "linuxbrew",
    }
)
EXAMPLE_DOMAINS = re.compile(r"(?:^|\.)(?:example\.(?:com|org|net)|localhost|invalid|test)$", re.IGNORECASE)
USER_NAME = r"([A-Za-z0-9][A-Za-z0-9._-]*)"
USER_PATHS = (
    re.compile(r"\b[A-Za-z]:(?:\\{1,2}|/)Users(?:\\{1,2}|/)" + USER_NAME, re.IGNORECASE),
    re.compile(r"\\\\[\w.-]+\\(?:[\w$.-]+\\)?Users\\" + USER_NAME, re.IGNORECASE),  # UNC: \\host\c$\Users\name
    re.compile(r"/mnt/[a-z]/Users/" + USER_NAME, re.IGNORECASE),
    re.compile(r"(?<![\w.\-])/(?:home|Users)/" + USER_NAME),  # also file:///home/name
)
EMAIL = re.compile(r"\b([A-Za-z0-9._%+-]+)@([A-Za-z][A-Za-z0-9-]*(?:\.[A-Za-z0-9-]+)*\.[A-Za-z]{2,})\b")
# The user part of a URL (after "://", up to "@") is not an e-mail; "?" and "#" end it, so a query keeps its e-mails.
URL_USER_BEFORE = re.compile(r"://[^\s/@?#]*$")
MACHINE = re.compile(r"\b(?:DESKTOP|LAPTOP)-(?!X{7}\b)[A-Z0-9]{7}\b")  # DESKTOP-XXXXXXX is a placeholder


def mask(text: str) -> str:
    return text[:1] + "***"


def allowed_email(local: str, domain: str, ssh_remote: bool) -> bool:
    address = f"{local}@{domain}".lower()
    return (
        address.endswith(NOREPLY_SUFFIX)
        or address == GITHUB_WEB_COMMITTER
        or (local == "git" and ssh_remote)  # git@github.com:owner/repo.git, not a git@ mailbox
        or bool(EXAMPLE_DOMAINS.search(domain))
    )


def is_test_file(name: str) -> bool:
    path = name.replace("\\", "/")
    return path.startswith("tests/") or "/tests/" in path or Path(path).name.startswith("tst_")


def line_findings(line: str, marker_allowed: bool = False) -> list[str]:
    # The marker counts only in test files, so it cannot hide real data in code or docs (PR #19 review, cubic).
    if marker_allowed and EXAMPLE_MARKER in line:
        return []
    found = []
    for pattern in USER_PATHS:
        for match in pattern.finditer(line):
            name = match.group(1)
            if len(name) >= MIN_USER_NAME and name.lower() not in GENERIC_USERS:
                found.append(f"path with user name {mask(name)}")
    for match in EMAIL.finditer(line):
        url_user = URL_USER_BEFORE.search(line[: match.start()]) is not None
        ssh_remote = line[match.end() : match.end() + 1] == ":"
        if not url_user and not allowed_email(match.group(1), match.group(2), ssh_remote):
            found.append(f"e-mail {mask(match.group(1))}@{match.group(2)}")
    found.extend(f"machine name {mask(match.group(0))}" for match in MACHINE.finditer(line))
    return found


def decoded_text(data: bytes) -> str | None:
    """UTF-8 text, or UTF-16 with a byte order mark (Windows .ps1/.reg/.txt); None for binary files."""
    if data.startswith((b"\xff\xfe", b"\xfe\xff")):
        return data.decode("utf-16", errors="replace")
    if b"\0" in data[:BINARY_PROBE_BYTES]:
        return None
    return data.decode("utf-8", errors="replace")


def text_findings(name: str, data: bytes) -> list[str]:
    text = decoded_text(data)
    if text is None:
        return []
    marker_allowed = is_test_file(name)
    return [
        f"{name}:{number}: {item}"
        for number, line in enumerate(text.splitlines(), 1)
        for item in line_findings(line, marker_allowed)
    ]


def git(*args: str) -> str:
    return subprocess.run(["git", *args], check=True, capture_output=True, text=True, encoding="utf-8").stdout


def identity_problem(role: str, email: str) -> str | None:
    lowered = email.lower()
    if lowered.endswith(NOREPLY_SUFFIX) and "[bot]" not in lowered:
        return None
    if role == "committer" and lowered == GITHUB_WEB_COMMITTER:
        return None
    return f"{role} e-mail {mask(email)} is not a person's GitHub noreply address"


def ident_email(ident: str) -> str:
    match = re.search(r"<([^>]*)>", ident)
    return match.group(1) if match else ""


def identity_findings() -> list[str]:
    found = []
    for role, variable in (("author", "GIT_AUTHOR_IDENT"), ("committer", "GIT_COMMITTER_IDENT")):
        problem = identity_problem(role, ident_email(git("var", variable)))
        if problem:
            found.append(f"next commit: {problem}")
    return found


def commit_findings(revision_range: str) -> list[str]:
    found = []
    for row in git("log", "--format=%H%x00%ae%x00%ce", revision_range).splitlines():
        commit, author, committer = row.split("\0")
        for role, email in (("author", author), ("committer", committer)):
            problem = identity_problem(role, email)
            if problem:
                found.append(f"{commit[:10]}: {problem}")
    return found


def tree_findings() -> list[str]:
    found = []
    for name in git("ls-files", "-z").split("\0"):
        if name and Path(name).is_file():
            found.extend(text_findings(name, Path(name).read_bytes()))
    return found


def self_test() -> None:
    users = "Users"
    windows = "C:" + "\\" + users + "\\" + "alice" + "\\repo"
    assert line_findings(windows) == ["path with user name a***"], line_findings(windows)
    assert line_findings("C:" + "\\\\" + users + "\\\\" + "bob")  # escaped backslashes in C strings
    assert line_findings("/mnt/c/" + users + "/carol/x")
    assert line_findings("cd /" + "home/dave/repo")
    assert line_findings("/" + users + "/erin/Library")
    assert line_findings("file:///" + "home/gina/a.png")
    assert line_findings("\\\\" + "server\\c$\\" + users + "\\hank\\share")
    for placeholder in (
        "C:\\" + users + "\\<user>",
        "/home/$USER",
        "C:\\" + users + "\\%USERNAME%",
        "/home/runner/work",
        "C:\\" + users + "\\Public",
        "https://host.com/" + users + "/frank",
        "$env:USERPROFILE\\x",
        "C:/" + users + "/x/Downloads",
        "C:\\" + users + "\\YourName",
        "/" + "home/node/app",
        "DESKTOP-" + "XXXXXXX",
    ):
        assert not line_findings(placeholder), placeholder
    assert not line_findings("https://" + "someone@" + "host.corp/path")
    assert not line_findings("https://" + "user:pass@" + "host.corp/path")
    assert line_findings("mail me: " + "jane.doe" + "@" + "corp.com.br")
    for ok in (
        "1+x" + NOREPLY_SUFFIX,
        "a@" + "example.com",
        "git@" + "github.com:o/r.git",
        "git@" + "bitbucket.org:o/r.git",
        "actions/checkout@v4",
        "pkg@1.2.3",
        "uses: x/y@34e1148",
        GITHUB_WEB_COMMITTER,
    ):
        assert not line_findings(ok), ok
    assert line_findings("host " + "DESKTOP-" + "AB12CD3")
    assert identity_problem("author", "1+x" + NOREPLY_SUFFIX) is None
    assert identity_problem("author", "1+bot[bot]" + NOREPLY_SUFFIX)
    assert identity_problem("author", GITHUB_WEB_COMMITTER)
    assert identity_problem("committer", GITHUB_WEB_COMMITTER) is None
    assert identity_problem("committer", "x@" + "gmail.com")
    marked = (windows + "  // " + EXAMPLE_MARKER).encode()
    assert text_findings("tests/unit/a.cpp", marked) == []
    assert text_findings("app/qml/tst_a.qml", marked) == []
    assert text_findings("src/a.cpp", marked)  # the marker does not hide data outside test files
    assert line_findings("mail " + "git@" + "corp.com.br today")  # a git@ mailbox, not an ssh remote
    assert line_findings("https://" + "host.corp?mail=" + "jane" + "@" + "corp.com")  # e-mail in a query
    assert text_findings("b.bin", b"\0" + windows.encode()) == []
    assert text_findings("u16.ps1", windows.encode("utf-16")) == ["u16.ps1:1: path with user name a***"]
    print("personal_data self-test: ok")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("files", nargs="*")
    parser.add_argument("--identity", action="store_true")
    parser.add_argument("--tree", action="store_true")
    parser.add_argument("--commits")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return 0
    found = []
    if args.identity:
        found += identity_findings()
    if args.commits:
        found += commit_findings(args.commits)
    if args.tree:
        found += tree_findings()
    for name in args.files:
        found += text_findings(name, Path(name).read_bytes())
    for item in found:
        print(item)
    if found:
        print(f"personal_data: {len(found)} finding(s); remove the data (see the docstring for what is accepted)")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
