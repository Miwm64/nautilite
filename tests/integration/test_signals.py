def test_sigterm(run_nautilite):
    result = run_nautilite("/bin/sh", "-c", "kill -TERM $$")

    assert result.returncode == 143
