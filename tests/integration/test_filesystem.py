def test_working_directory(run_nautilite, tmp_path):
    result = run_nautilite("/bin/pwd", cwd=tmp_path)

    assert result.returncode == 0
    assert result.stdout.strip() == str(tmp_path)


def test_relative_program(run_nautilite, tmp_path):
    (tmp_path / "program").symlink_to("/bin/true")
    result = run_nautilite("./program", cwd=tmp_path)

    assert result.returncode == 0
