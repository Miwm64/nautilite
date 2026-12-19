#!/usr/bin/env bash
set -eu

unshare -Urnmpf --mount-proc true || exit 77
base=$(mktemp -d /tmp/nautilite-test.XXXXXXXX)
trap 'rm -rf -- "$base"' EXIT
mkdir -p "$base"/{rw/secret,rw/downloads,ro}
touch "$base"/{hidden,rw/secret/marker,ro/marker}
cp /bin/true "$base/rw/downloads/program"
ln -s "$base/ro" "$base/rw/link"

cat >"$base/config" <<TOML
[namespaces]
mnt = true
pid = true
[filesystem]
deny = ["$base/rw/secret"]
noexec = ["$base/rw/downloads"]
allow = ["$base/rw"]
readonly = ["$base/ro"]
tmpfs = ["/tmp"]
TOML

# LeakSanitizer cannot inspect processes in the nested user namespace.
run() {
    ASAN_OPTIONS=detect_leaks=0 unshare --map-current-user --keep-caps -nm "$binary" -c "$base/config" "$@"
}
binary=$1
ln -s /bin/sh "$base/ro/shell"
(
    cd "$base/ro"
    run ./shell -ec 'test "$PWD" = "$1"; test -f marker; if touch write; then exit 1; fi' sh "$PWD"
)
(
    cd "$base/rw"
    run /bin/sh -c 'touch relative'
    test -f relative
)
mkdir "$base/hidden-dir"
(
    cd "$base/hidden-dir"
    run /bin/sh -c 'test "$PWD" = /'
    run bin/true 2>"$base/error" && exit 1 || test "$?" = 127
    grep -Fq "chdir '$PWD'" "$base/error"
)
(
    umask 077
    run /bin/sh -ec 'test "$(stat -c %a "$1")" = 755; test "$(umask)" = 0077' sh "$base"
)
cp /proc/self/mountinfo "$base/before"
for pass in 1 2; do
    run /bin/sh -ec '
        test "$$" = 1
        test "$PWD" = /
        test -d /proc/1
        test ! -e /proc/self/fd/8
        test ! -e /.old_root
        test ! -e "$1/hidden"
        test ! -e "$1/rw/secret/marker"
        test -f "$1/ro/marker"
        if touch "$1/ro/write"; then exit 1; fi
        test ! -e /tmp/private
        touch /tmp/private "$1/rw/write"
    ' sh "$base" 8</
    test -f "$base/rw/write"
    test ! -e "$base/ro/write"
    test -f "$base/rw/secret/marker"
done
run "$base/rw/downloads/program" && exit 1 || test "$?" = 126
run /missing && exit 1 || test "$?" = 127
for path in link missing; do
    sed -i "s|rw/secret|rw/$path|" "$base/config"
    run /bin/true 2>"$base/error" && exit 1 || test "$?" = 125
    grep -Fq "mask '$base/rw/$path'" "$base/error"
    sed -i "s|rw/$path|rw/secret|" "$base/config"
done
test ! -e "$base/rw/missing"
sed -i "s|^allow = .*|allow = [\"$base/missing\"]|" "$base/config"
run /bin/true 2>"$base/error" && exit 1 || test "$?" = 125
grep -Fq "bind mount '$base/missing'" "$base/error"
cmp "$base/before" /proc/self/mountinfo

cat >"$base/config" <<TOML
namespaces.mnt = true
filesystem.tmpfs = ["~/sandbox-test"]
TOML
SUDO_UID=$(id -u) run /bin/sh -c 'test -d "$1/sandbox-test"' sh "$(getent passwd "$(id -u)" | cut -d: -f6)"
SUDO_UID=invalid unshare -Ur "$binary" -c "$base/config" /bin/true && exit 1 || test "$?" = 2
