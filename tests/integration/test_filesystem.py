def test_working_directory(run_nautilite, tmp_path):
    result = run_nautilite("/bin/pwd", cwd=tmp_path)

    assert result.returncode == 0
    assert result.stdout.strip() == str(tmp_path)
