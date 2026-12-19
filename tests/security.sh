#!/usr/bin/env bash
set -eu
binary=$1
probe=$2
base=$(mktemp -d)
trap 'rm -rf "$base"' EXIT
export ASAN_OPTIONS=detect_leaks=0
sets="Inh Prm Eff Amb"
case "$3" in
    ordinary)
        "$binary" "$probe" "$(id -u)" "$(id -g)" 0 >"$base/status"
        printf 'security.uid=%s\nsecurity.gid=%s\n' "$((UID + 1))" "$(id -g)" >"$base/config"
        "$binary" -c "$base/config" /bin/touch "$base/ran" 2>"$base/error" && exit 1 || test "$?" = 125
        grep -q 'child setup failed: setgroups' "$base/error"
        test ! -e "$base/ran"
        ;;
    namespace)
        unshare --map-current-user --keep-caps true || exit 77
        env -u SUDO_UID -u SUDO_GID unshare -Ur "$binary" /bin/true && exit 1 || test "$?" = 2
        unshare --map-current-user --keep-caps "$binary" "$probe" "$(id -u)" "$(id -g)" 0 >"$base/status"
        sets+=" Bnd"
        ;;
    denied)
        unshare -Ur setpriv --bounding-set=-setpcap /bin/true || exit 77
        SUDO_UID=1000 SUDO_GID=1001 unshare -Ur setpriv --bounding-set=-setpcap \
            "$binary" /bin/touch "$base/ran" 2>"$base/error" && exit 1 || test "$?" = 125
        grep -Fq 'child setup failed: PR_CAPBSET_DROP' "$base/error"
        test ! -e "$base/ran"
        exit 0
        ;;
    identity)
        # A mapped namespace root may still lack permission to drop capabilities or change IDs.
        unshare -Ur --map-auto setpriv --bounding-set=-all --clear-groups \
            --regid=1001 --reuid=1000 /bin/true || exit 77
        chmod 755 "$base"
        cp "$probe" "$base/probe"
        printf "security.uid=1000\nsecurity.gid=1001\n" >"$base/config"
        unshare -Ur --map-auto "$binary" -c "$base/config" "$base/probe" 1000 1001 1 >/dev/null
        SUDO_UID=1000 SUDO_GID=1001 unshare -Ur --map-auto "$binary" "$base/probe" 1000 1001 1 >"$base/status"
        sets+=" Bnd"
        ;;
esac
for set in $sets; do
    grep -Eq "^Cap$set:[[:space:]]+0+$" "$base/status"
done
