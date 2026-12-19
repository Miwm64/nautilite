#!/usr/bin/env bash
set -eu
binary=$1
base=$(mktemp -d)
trap 'rm -rf "$base"' EXIT
export NAUTILITE_PARENT_ONLY=secret

"$binary" /usr/bin/env >"$base/out"
test ! -s "$base/out"
echo '[environment]' >"$base/config"
"$binary" -c "$base/config" /usr/bin/env >"$base/out"
test ! -s "$base/out"

cat >>"$base/config" <<'TOML'
HOME = "/home/example"
EMPTY = ""
"custom-name" = "$HOME/a b=c"
TOML
"$binary" -c "$base/config" /usr/bin/env >"$base/out"
printf '%s\n' 'HOME=/home/example' 'EMPTY=' 'custom-name=$HOME/a b=c' >"$base/expected"
diff -u "$base/expected" "$base/out"
