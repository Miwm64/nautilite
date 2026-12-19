import subprocess

import pytest


def test_working_directory(run_nautilite, tmp_path):
    result = run_nautilite("/bin/pwd", cwd=tmp_path)

    assert result.returncode == 0
    assert result.stdout.strip() == str(tmp_path)


def test_relative_program(run_nautilite, tmp_path):
    (tmp_path / "program").symlink_to("/bin/true")
    result = run_nautilite("./program", cwd=tmp_path)

    assert result.returncode == 0


@pytest.mark.privileged
def test_hidden_file(nautilite, make_config, tmp_path):
    hidden = tmp_path / "hidden"
    hidden.mkdir()
    secret = hidden / "secret"
    secret.write_text("private")
    config = make_config(f"""
        namespaces.mnt = true
        filesystem.allow = ["{tmp_path}"]
        filesystem.deny = ["{hidden}"]
    """)

    subprocess.run([
        "unshare", "--map-current-user", "--keep-caps", "-nm",
        nautilite, "-c", config, "/bin/sh", "-c",
        'test -f "$1" && test ! -e "$2"', "sh", config, secret,
    ], check=True, timeout=5)
    assert secret.exists()
