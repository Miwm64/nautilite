import os
import subprocess

import pytest


@pytest.mark.privileged
def test_uts_namespace(nautilite, make_config):
    config = make_config("namespaces.uts = true")
    child = subprocess.check_output([
        "unshare", "--map-current-user", "--keep-caps",
        nautilite, "-c", config, "/usr/bin/readlink", "/proc/self/ns/uts",
    ], text=True, timeout=5)

    assert child.strip() != os.readlink("/proc/self/ns/uts")
