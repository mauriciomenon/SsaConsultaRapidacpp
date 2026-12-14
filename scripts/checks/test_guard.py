#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# ///
"""Fails when a test, or an assert in a test file, disappears between two git trees.

Owner 2026-12-14: a fix must never delete an earlier fix or test, and that must be checked by a tool, not left to an
agent's memory (AGENTS.md: an existing test is a contract; removing or loosening one is the owner's decision).
A removal the owner ordered is accepted when docs/development/approved-test-removals.md names the test or the file.

Checked: Catch2 TEST_CASE names, QtTest slots (the void name() functions in a slots section), QML test_ functions,
and the count of asserts per test file (REQUIRE/CHECK/QCOMPARE/QVERIFY/compare/verify...).

Usage:
  scripts/checks/test_guard.py --base <rev> [--head <rev>]   compare two commits (CI)
  scripts/checks/test_guard.py --staged [--base HEAD]        compare the staged files with HEAD (pre-commit)
  scripts/checks/test_guard.py --self-test
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys

APPROVALS = "docs/development/approved-test-removals.md"
TEST_SUFFIXES = (".cpp", ".h", ".hpp", ".qml")

CATCH2_CASE = re.compile(r'\bTEST_CASE\s*\(\s*"((?:[^"\\]|\\.)*)"')
QML_TEST = re.compile(r"\bfunction\s+(test_\w+)\s*\(")
SLOTS_START = re.compile(r"^\s*(?:private|public|protected)\s+(?:slots|Q_SLOTS)\s*:")
SECTION_END = re.compile(r"^\s*(?:(?:private|public|protected)\s*:|signals\s*:|Q_SIGNALS\s*:|};)")
SLOT = re.compile(r"^\s*void\s+(\w+)\s*\(\s*\)")
CPP_ASSERT = re.compile(
    r"\b(?:REQUIRE|CHECK|REQUIRE_FALSE|CHECK_FALSE|REQUIRE_THAT|CHECK_THAT|REQUIRE_THROWS\w*|CHECK_THROWS\w*"
    r"|REQUIRE_NOTHROW|CHECK_NOTHROW|STATIC_REQUIRE|QCOMPARE|QVERIFY\w*|QTRY_COMPARE\w*|QTRY_VERIFY\w*)\s*\("
)
QML_ASSERT = re.compile(r"\b(?:compare|verify|tryCompare|tryVerify|fuzzyCompare)\s*\(")


def is_test_file(path: str) -> bool:
    name = path.rsplit("/", 1)[-1]
    in_tests = path.startswith("tests/") or "/tests/" in path
    return (in_tests and path.endswith(TEST_SUFFIXES)) or (name.startswith("tst_") and name.endswith(".qml"))


def test_names(path: str, text: str) -> set[str]:
    if path.endswith(".qml"):
        return set(QML_TEST.findall(text))
    names = set(CATCH2_CASE.findall(text))
    in_slots = False
    for line in text.splitlines():
        if SLOTS_START.match(line):
            in_slots = True
        elif SECTION_END.match(line):
            in_slots = False
        elif in_slots and (slot := SLOT.match(line)):
            names.add(slot.group(1))
    return names


def assert_count(path: str, text: str) -> int:
    pattern = QML_ASSERT if path.endswith(".qml") else CPP_ASSERT
    return len(pattern.findall(text))


def git(*args: str) -> str:
    return subprocess.run(
        ["git", *args], check=True, capture_output=True, text=True, encoding="utf-8", errors="replace"
    ).stdout


def file_at(rev: str | None, path: str) -> str:
    # rev None = the staged copy (index).
    spec = f":{path}" if rev is None else f"{rev}:{path}"
    # A file missing at that revision (added or deleted) reads as empty.
    result = subprocess.run(
        ["git", "show", spec], check=False, capture_output=True, text=True, encoding="utf-8", errors="replace"
    )
    return result.stdout if result.returncode == 0 else ""


def changed_test_files(base: str, head: str | None) -> list[tuple[str, str]]:
    """(old path, new path) of the test files modified, renamed or deleted between base and head."""
    target = ["--cached", base] if head is None else [base, head]
    lines = git("diff", "--name-status", "-M", "--diff-filter=DMR", *target).splitlines()
    pairs = []
    for line in lines:
        fields = line.split("\t")
        status, old = fields[0], fields[1]
        new = fields[2] if status.startswith("R") else ("" if status == "D" else old)
        if is_test_file(old):
            pairs.append((old, new))
    return pairs


def head_test_files(head: str | None) -> list[str]:
    listing = git("ls-files") if head is None else git("ls-tree", "-r", "--name-only", head)
    return [path for path in listing.splitlines() if is_test_file(path)]


def find_removals(
    base_files: dict[str, str], head_files: dict[str, str], pairs: list[tuple[str, str]], approvals: str
) -> list[str]:
    head_names: set[str] = set()
    for path, text in head_files.items():
        head_names |= test_names(path, text)
    problems = []
    for old, new in pairs:
        before = base_files.get(old, "")
        after = head_files.get(new, "") if new else ""
        for name in sorted(test_names(old, before) - head_names):
            if name not in approvals:
                problems.append(f"teste removido ou renomeado: {name} ({old})")
        lost = assert_count(old, before) - (assert_count(new, after) if new else 0)
        if lost > 0 and old not in approvals and (new or old) not in approvals:
            problems.append(f"{lost} assert(s) a menos em {new or old}")
    return problems


def self_test() -> None:
    cpp_before = (
        'TEST_CASE("keeps a") { REQUIRE(a == 1); CHECK(b); }\n'
        'TEST_CASE("keeps b") { REQUIRE(true); }\n'
        "class T : public QObject {\n  private slots:\n    void slot_one() {\n      QCOMPARE(x, 1);\n    }\n"
        "    void slot_two() { QVERIFY(y); }\n  private:\n    void helper() {}\n};\n"
    )
    cpp_after = cpp_before.replace('TEST_CASE("keeps b") { REQUIRE(true); }\n', "").replace(
        "    void slot_two() { QVERIFY(y); }\n", ""
    )
    qml_before = "function test_one() { compare(a, 1); verify(b) }\nfunction test_two() { tryCompare(c, 'x', 2) }\n"
    qml_after = "function test_one() { compare(a, 1) }\n"
    assert test_names("tests/a.cpp", cpp_before) == {"keeps a", "keeps b", "slot_one", "slot_two"}
    assert assert_count("tests/a.cpp", cpp_before) == 5
    assert test_names("x/tst_a.qml", qml_before) == {"test_one", "test_two"}
    assert assert_count("x/tst_a.qml", qml_before) == 3
    problems = find_removals(
        {"tests/a.cpp": cpp_before, "x/tst_a.qml": qml_before},
        {"tests/a.cpp": cpp_after, "x/tst_a.qml": qml_after},
        [("tests/a.cpp", "tests/a.cpp"), ("x/tst_a.qml", "x/tst_a.qml")],
        "",
    )
    assert any("keeps b" in p for p in problems), problems
    assert any("slot_two" in p for p in problems), problems
    assert any("test_two" in p for p in problems), problems
    assert any("2 assert(s) a menos em tests/a.cpp" in p for p in problems), problems
    assert any("2 assert(s) a menos em x/tst_a.qml" in p for p in problems), problems
    assert not any("helper" in p for p in problems), problems
    moved = find_removals(
        {"tests/a.cpp": cpp_before},
        {"tests/a.cpp": cpp_after, "tests/b.cpp": cpp_before},
        [("tests/a.cpp", "tests/a.cpp")],
        "tests/a.cpp",
    )
    assert moved == [], moved
    approved = find_removals(
        {"tests/a.cpp": cpp_before},
        {"tests/a.cpp": cpp_after},
        [("tests/a.cpp", "tests/a.cpp")],
        "keeps b slot_two tests/a.cpp",
    )
    assert approved == [], approved
    print("test_guard self-test: ok")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--base", default="HEAD")
    parser.add_argument("--head")
    parser.add_argument("--staged", action="store_true")
    parser.add_argument("--self-test", action="store_true")
    options = parser.parse_args()
    if options.self_test:
        self_test()
        return 0
    head = None if options.staged else (options.head or "HEAD")
    pairs = changed_test_files(options.base, head)
    if not pairs:
        print("test_guard: nenhum arquivo de teste alterado, renomeado ou apagado")
        return 0
    base_files = {old: file_at(options.base, old) for old, _ in pairs}
    head_files = {path: file_at(head, path) for path in head_test_files(head)}
    problems = find_removals(base_files, head_files, pairs, file_at(head, APPROVALS))
    if problems:
        print("test_guard: teste ou assert sumiu sem ordem do dono registrada em " + APPROVALS)
        for problem in problems:
            print("  - " + problem)
        return 1
    print(f"test_guard: {len(pairs)} arquivo(s) de teste conferido(s), nenhum teste ou assert removido")
    return 0


if __name__ == "__main__":
    sys.exit(main())
