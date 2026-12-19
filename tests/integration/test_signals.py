def test_sigterm(run_nautilite):
    result = run_nautilite("/bin/sh", "-c", "kill -TERM $$")

    assert result.returncode == 143


def test_forward_sigterm(run_nautilite):
    command = "trap 'exit 42' TERM; kill -TERM $PPID; sleep 1"
    result = run_nautilite("/bin/sh", "-c", command)

    assert result.returncode == 42
