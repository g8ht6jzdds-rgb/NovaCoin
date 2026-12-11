#!/usr/bin/env python3
"""Run a bounded RPC HTTP parser smoke test on disposable corpus copies."""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


MAX_SEED_BYTES = 8_448


def fail(message: str) -> int:
    print(message, file=sys.stderr)
    return 1


def main() -> int:
    if len(sys.argv) != 4:
        return fail("usage: run_http_request_fuzz_smoke.py FUZZER CORPUS_DIR ARTIFACT_DIR")

    fuzzer = Path(sys.argv[1])
    corpus_dir = Path(sys.argv[2])
    artifact_dir = Path(sys.argv[3])
    if not fuzzer.is_file():
        return fail(f"fuzzer executable not found: {fuzzer}")
    try:
        entries = sorted(corpus_dir.iterdir(), key=lambda entry: entry.name)
        if not entries:
            return fail("fuzz seed corpus is empty")
        for entry in entries:
            if entry.is_symlink() or not entry.is_file():
                return fail(f"fuzz seeds must be regular files: {entry.name}")
            if entry.stat().st_size > MAX_SEED_BYTES:
                return fail(f"fuzz seed exceeds {MAX_SEED_BYTES} bytes: {entry.name}")
        artifact_dir.mkdir(parents=True, exist_ok=True)
    except OSError as error:
        return fail(f"cannot prepare parser fuzz smoke: {error}")

    with tempfile.TemporaryDirectory(prefix="novacoin-http-request-fuzz-") as temporary:
        disposable_corpus = Path(temporary) / "corpus"
        try:
            disposable_corpus.mkdir()
            for entry in entries:
                shutil.copyfile(entry, disposable_corpus / entry.name)
        except OSError as error:
            return fail(f"cannot copy disposable fuzz corpus: {error}")

        command = [
            str(fuzzer),
            "-seed=20261127",
            "-runs=500",
            "-max_len=1008192",
            "-rss_limit_mb=256",
            "-timeout=2",
            f"-artifact_prefix={artifact_dir}{os.sep}",
            str(disposable_corpus),
        ]
        print("running bounded RPC HTTP parser fuzz smoke (500 inputs)")
        try:
            result = subprocess.run(command, check=False, timeout=45)
        except subprocess.TimeoutExpired:
            return fail("RPC HTTP parser fuzz smoke exceeded 45 seconds")
        return result.returncode


if __name__ == "__main__":
    raise SystemExit(main())
