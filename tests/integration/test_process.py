def test_exit_code(run_nautilite):
    result = run_nautilite("/bin/sh", "-c", "exit 42")

    assert result.returncode == 42


def test_arguments(run_nautilite):
    result = run_nautilite("/usr/bin/printf", "<%s>", "a b", "")

    assert result.returncode == 0
    assert result.stdout == "<a b><>"


def test_missing_executable(run_nautilite, tmp_path):
    result = run_nautilite(tmp_path / "missing")

    assert result.returncode == 127
    assert "missing" in result.stderr


def test_inherited_fd(run_nautilite, tmp_path):
    with (tmp_path / "file").open("w") as file:
        fd = file.fileno()
        result = run_nautilite("/bin/test", "!", "-e", f"/proc/self/fd/{fd}", pass_fds=(fd,))

    assert result.returncode == 0


def test_timeout(run_nautilite, make_config):
    config = make_config("limits.timeout_ms = 100")
    result = run_nautilite("-c", config, "/bin/sh", "-c", "sleep 10 & wait")

    assert result.returncode == 124
    assert "timed out" in result.stderr


def test_stats(run_nautilite, make_config):
    config = make_config("limits.timeout_ms = 5000")
    result = run_nautilite("--stats", "-c", config, "/bin/sh", "-c", "echo hello; exit 42")

    assert result.returncode == 42
    assert result.stdout == "hello\n"
    assert "Elapsed:" in result.stderr
    assert "CPU time:" in result.stderr
    assert "Peak RSS:" in result.stderr
    assert "Exit code: 42" in result.stderr
