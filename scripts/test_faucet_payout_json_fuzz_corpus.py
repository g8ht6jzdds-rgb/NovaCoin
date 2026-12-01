#!/usr/bin/env python3
"""Verify the exact, bounded seed corpus for the faucet payout JSON parser."""

from __future__ import annotations

from hashlib import sha256
from pathlib import Path, PurePosixPath
import re
import sys


ROOT = Path(__file__).resolve().parents[1]
CORPUS = ROOT / "fuzz" / "corpus" / "faucet_payout_json"
MANIFEST = ROOT / "fuzz" / "corpus" / "faucet_payout_json.sha256"


def fail(message: str) -> None:
    print(message, file=sys.stderr)
    raise SystemExit(1)


def main() -> None:
    if MANIFEST.is_symlink() or not MANIFEST.is_file():
        fail(f"missing corpus manifest: {MANIFEST}")
    if CORPUS.is_symlink() or not CORPUS.is_dir():
        fail(f"missing or symlinked corpus directory: {CORPUS}")
    try:
        lines = MANIFEST.read_text(encoding="ascii").splitlines()
    except (OSError, UnicodeError) as error:
        fail(f"cannot read corpus manifest: {error}")

    entries: list[tuple[str, str]] = []
    for number, line in enumerate(lines, 1):
        match = re.fullmatch(r"([0-9a-f]{64})  (.+)", line)
        if match is None:
            fail(f"manifest line {number} has invalid syntax")
        digest, relative = match.groups()
        path = PurePosixPath(relative)
        if (
            path.is_absolute()
            or ".." in path.parts
            or "\\" in relative
            or not relative.startswith(
                "fuzz/corpus/faucet_payout_json/"
            )
        ):
            fail(f"manifest line {number} escapes its corpus")
        entries.append((digest, relative))

    paths = [relative for _, relative in entries]
    if paths != sorted(paths) or len(paths) != len(set(paths)):
        fail("manifest paths must be unique and ordinally sorted")

    corpus_paths = list(CORPUS.rglob("*"))
    for path in corpus_paths:
        if path.is_symlink():
            fail(f"symlinked corpus entry is not allowed: {path}")
    expected = sorted(
        path.relative_to(ROOT).as_posix() for path in corpus_paths if path.is_file()
    )
    if paths != expected:
        fail(f"manifest membership mismatch: listed={paths!r}, files={expected!r}")

    for digest, relative in entries:
        path = ROOT.joinpath(*PurePosixPath(relative).parts)
        if path.is_symlink() or not path.is_file():
            fail(f"missing corpus seed: {relative}")
        actual = sha256(path.read_bytes()).hexdigest()
        if actual != digest:
            fail(f"SHA-256 mismatch: {relative}")

    print(f"verified {len(entries)} faucet payout JSON corpus seeds")


if __name__ == "__main__":
    main()
