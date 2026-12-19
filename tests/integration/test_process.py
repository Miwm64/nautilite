def test_exit_code(run_nautilite):
    result = run_nautilite("/bin/sh", "-c", "exit 42")

    assert result.returncode == 42
