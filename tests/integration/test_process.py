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
