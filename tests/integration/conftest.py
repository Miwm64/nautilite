import os
import subprocess
from pathlib import Path

import pytest


@pytest.fixture(scope="session")
def nautilite():
    path = os.getenv("NAUTILITE_BIN")
    if not path:
        pytest.fail("Set NAUTILITE_BIN or run make test-integration")
    binary = Path(path).resolve()
    if not binary.is_file() or not os.access(binary, os.X_OK):
        pytest.fail(f"Cannot execute {binary}")
    return binary


@pytest.fixture
def run_nautilite(nautilite):
    def run(*args, timeout=5, **kwargs):
        return subprocess.run(
            [nautilite, *args], capture_output=True, text=True, timeout=timeout, **kwargs
        )

    return run


@pytest.fixture
def make_config(tmp_path):
    def create(content):
        path = tmp_path / "config.toml"
        path.write_text(content, encoding="utf-8")
        return path

    return create


@pytest.fixture
def unshare():
    def require(flags):
        command = ["unshare", "--map-current-user", "--keep-caps"]
        probe = subprocess.run([*command, flags, "true"], capture_output=True, text=True)
        if probe.returncode:
            pytest.skip(probe.stderr.strip())
        return command

    return require
