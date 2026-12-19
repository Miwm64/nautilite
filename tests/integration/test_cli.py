def test_help(run_nautilite):
    result = run_nautilite("--help")

    assert result.returncode == 0, result.stderr
    assert "Usage: nautilite" in result.stdout
