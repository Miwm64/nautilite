def test_no_new_privs(run_nautilite):
    result = run_nautilite("/bin/cat", "/proc/self/status")

    assert result.returncode == 0
    assert "NoNewPrivs:\t1" in result.stdout.splitlines()


def test_effective_capabilities(run_nautilite):
    result = run_nautilite("/bin/cat", "/proc/self/status")

    assert result.returncode == 0
    assert "CapEff:\t0000000000000000" in result.stdout.splitlines()
