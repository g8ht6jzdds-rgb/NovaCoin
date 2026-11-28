import subprocess
import sys

def main() -> int:
    if len(sys.argv) != 2:
        print("usage: readiness_vectors_output.py EXECUTABLE", file=sys.stderr)
        return 2

    try:
        result = subprocess.run(
            [sys.argv[1]],
            capture_output=True,
            check=False,
            timeout=60,
        )
    except (OSError, subprocess.TimeoutExpired) as exc:
        print(f"readiness fixture execution failed: {exc}", file=sys.stderr)
        return 1

    if result.returncode != 0:
        sys.stderr.buffer.write(result.stderr)
        print(
            f"readiness fixture exited with status {result.returncode}",
            file=sys.stderr,
        )
        return 1

    if result.stderr:
        sys.stderr.buffer.write(result.stderr)
        print("readiness fixture wrote unexpected stderr", file=sys.stderr)
        return 1

    if b"\r" in result.stdout:
        print("readiness fixture output must use LF-only line endings", file=sys.stderr)
        return 1

    lines = result.stdout.splitlines()
    expected_depths = [b"1", b"10", b"100"]
    if (
        not result.stdout.endswith(b"\n")
        or len(lines) != len(expected_depths)
        or [line.split(b"|", maxsplit=1)[0] for line in lines] != expected_depths
    ):
        print("readiness fixture output has invalid record framing", file=sys.stderr)
        return 1

    try:
        result.stdout.decode("ascii")
    except UnicodeDecodeError:
        print("readiness fixture output must be ASCII", file=sys.stderr)
        return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
