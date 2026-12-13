"""Helpers for building and locating the host-side QOA converter."""

import hashlib
import os
import platform
import shutil
import struct
import subprocess
import sys
import tempfile
from contextlib import contextmanager
from pathlib import Path

try:
    import fcntl
except ImportError:
    fcntl = None


_ELF_MACHINES = {
    "aarch64": 183,
    "amd64": 62,
    "arm": 40,
    "armv6l": 40,
    "armv7l": 40,
    "i386": 3,
    "i486": 3,
    "i586": 3,
    "i686": 3,
    "ppc64le": 21,
    "riscv64": 243,
    "s390x": 22,
    "x86_64": 62,
}


def _is_native_linux_executable(path: Path) -> bool:
    if not sys.platform.startswith("linux"):
        return True

    expected_machine = _ELF_MACHINES.get(platform.machine().lower())
    if expected_machine is None:
        return True

    try:
        header = path.read_bytes()[:20]
    except OSError:
        return False

    if len(header) < 20 or header[:4] != b"\x7fELF":
        return False

    byte_order = {1: "<", 2: ">"}.get(header[5])
    return (
        byte_order is not None
        and struct.unpack(f"{byte_order}H", header[18:20])[0] == expected_machine
    )


@contextmanager
def _build_lock(qoa_dir: Path):
    if fcntl is None:
        yield
        return

    lock_name = hashlib.sha256(str(qoa_dir.resolve()).encode()).hexdigest()
    lock_path = Path(tempfile.gettempdir()) / f"p3d-qoaconv-{lock_name}.lock"
    with lock_path.open("a") as lock_file:
        fcntl.flock(lock_file, fcntl.LOCK_EX)
        try:
            yield
        finally:
            fcntl.flock(lock_file, fcntl.LOCK_UN)


def ensure_qoaconv() -> Path:
    env = os.environ.get("QOACONV")
    if env and Path(env).exists():
        return Path(env)

    qoa_dir = Path(__file__).resolve().parents[2] / "libs" / "p3d-qoa"
    if qoa_dir.exists():
        qoaconv = qoa_dir / "qoaconv"
        with _build_lock(qoa_dir):
            force_rebuild = not _is_native_linux_executable(qoaconv)
            command = ["make"]
            if force_rebuild:
                command.append("-B")
            command.append("qoaconv")
            made = subprocess.run(command, cwd=qoa_dir, capture_output=True, text=True)
            if made.returncode != 0:
                print(made.stdout + made.stderr, file=sys.stderr)
                raise subprocess.CalledProcessError(made.returncode, made.args)
            if qoaconv.exists():
                if not _is_native_linux_executable(qoaconv):
                    raise RuntimeError(
                        f"Built QOA converter is not compatible with this host: {qoaconv}"
                    )
                return qoaconv

    found = shutil.which("qoaconv")
    if found:
        return Path(found)
    raise FileNotFoundError("qoaconv not found (set QOACONV or build libs/p3d-qoa)")
