import os
import sys

import pytest


@pytest.mark.privileged
def test_pids_limit(run_nautilite, make_config):
    if not os.access("/sys/fs/cgroup/nautilite", os.W_OK):
        pytest.skip("Requires a writable Nautilite cgroup")

    config = make_config("limits.pids_max = 1")
    result = run_nautilite("-c", config, sys.executable, "-c", "import os; os.fork()")

    assert result.returncode == 1
    assert "BlockingIOError: [Errno 11]" in result.stderr
