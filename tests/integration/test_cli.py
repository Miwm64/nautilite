def test_help(run_nautilite):
    result = run_nautilite("--help")

    assert result.returncode == 0, result.stderr
    assert "Usage: nautilite" in result.stdout


def test_missing_program(run_nautilite):
    result = run_nautilite()

    assert result.returncode == 2
    assert "missing program" in result.stderr


def test_unknown_option(run_nautilite):
    result = run_nautilite("--unknown", "/bin/true")

    assert result.returncode == 2
    assert "unknown option" in result.stderr


def test_invalid_config(run_nautilite, make_config):
    config = make_config("invalid = [")
    result = run_nautilite("-c", config, "/bin/true")

    assert result.returncode == 2
    assert result.stderr
