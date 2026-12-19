import os
import subprocess


def test_uts_namespace(nautilite, unshare, make_config):
    config = make_config("namespaces.uts = true")
    child = subprocess.check_output([
        *unshare("-u"),
        nautilite, "-c", config, "/usr/bin/readlink", "/proc/self/ns/uts",
    ], text=True, timeout=5)

    assert child.strip() != os.readlink("/proc/self/ns/uts")
