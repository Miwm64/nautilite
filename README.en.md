# Nautilite

[Русский](README.md) · **English** · [![CI](https://github.com/Miwm64/nautilite/actions/workflows/ci.yml/badge.svg)](https://github.com/Miwm64/nautilite/actions/workflows/ci.yml)

**Nautilite** is a Linux sandbox for running programs with configurable permissions and resource limits.
For example, you can give a program read-only input, let it write to one output directory, isolate it from the host network and stop it after two seconds.

The command-line tool reads TOML. The C17 library takes the same settings through `nautilite_options`.

**Demo · 6 min 15 s** — [Watch on Google Drive](https://drive.google.com/file/d/1_GP1kel3sAvLMfs9vjQkUpTouICNrehX/view?usp=sharing) · [MP4 in this repository](demo/demo.mp4)

[Quick start](#quick-start) · [Isolation example](#isolation-example) · [Configuration](#configuration) · [CLI](#command-line) · [Architecture](#architecture) · [C API](#c-library) · [Tests](#tests) · [Troubleshooting](#troubleshooting)

## Quick start

Build with a C17 compiler (GCC or Clang), CMake 3.25+, GNU Make and Linux headers. Builds using glibc require version 2.36 or later for `mount_setattr`.
On Ubuntu 24.04, install `build-essential`, `cmake` and `git`. The [tomlc17](third_party/tomlc17) parser is included.

Run the commands as a regular user in the same terminal. The first example requires Linux 5.11+ with access to `clone3` and `close_range(CLOSE_RANGE_CLOEXEC)`.

```bash
git clone https://github.com/Miwm64/nautilite.git
cd nautilite
make CC=gcc BUILD_TYPE=Release
nt=./build/gcc-Release/nautilite
"$nt" --stats /bin/echo "Hello"
```

You should see `Hello` on stdout and statistics ending with `Exit code: 0` on stderr. The following examples use `nt` for the path to the executable. If you build with plain `make`, use `nt=./build/cc-Debug/nautilite`.

Without a configuration file, the program has access to the host filesystem and network as the current user. Namespaces and limits are off. The environment is empty and only the standard streams survive execution.

### Set a time limit

One line of TOML stops a ten-second sleep after half a second. A timeout works without root privileges or cgroups.

```bash
printf 'limits.timeout_ms = 500\n' > build/timeout.toml
"$nt" -c build/timeout.toml --stats /bin/sleep 10
echo "$?"
```

Nautilite reports `timed out after 500 ms` and `echo` prints `124`. Expect about 0.5 seconds of `Elapsed` time and almost zero `CPU time`. The timeout includes time spent waiting.

## Isolation example

Count words in a file and save the result on the host. In the same run, verify that the process cannot modify the input directory or read a private file.

### 1. Prepare the data

Create a temporary directory. Substitute its path and your UID and GID into a copy of the [full configuration](examples/full.toml). The original file stays unchanged.

```bash
demo=$(mktemp -d /tmp/nautilite-demo.XXXXXX)
mkdir -p "$demo/input/private" "$demo/output"
echo "one two three" > "$demo/input/text.txt"
echo "secret" > "$demo/input/private/key"

sed -e "s|~/nautilite-demo|$demo|g" \
    -e "s/^uid = .*/uid = $(id -u)/" \
    -e "s/^gid = .*/gid = $(id -g)/" \
    examples/full.toml > "$demo/full.toml"
```

### 2. Run without cgroups

This example requires Linux 5.12+, `unshare` from util-linux and permission to create user namespaces.
Remove the identity settings and the three cgroup limits from the copy. Keep the two-second timeout and all isolation rules. The `check` variable holds the commands for the shell inside the sandbox.

```bash
sed -E -e '/^(memory_bytes|cpu_percent|pids_max) =/d' \
       -e '/^\[security\]/,$d' "$demo/full.toml" > "$demo/local.toml"

check='
    echo "PID = $$"
    test ! -w "$1/input"
    test ! -r "$1/input/private/key"
    wc -w < "$1/input/text.txt" > "$1/output/count.txt"
    cat /proc/net/dev
'

unshare --map-current-user --keep-caps "$nt" -c "$demo/local.toml" \
    /bin/sh -eu -c "$check" sh "$demo" && cat "$demo/output/count.txt"
```

### 3. Verify the result

| Check | Expected result |
|---|---|
| Processes | The shell prints `PID = 2`. Nautilite runs a small init process as PID 1. |
| Network | Only the `lo` interface appears in `/proc/net/dev`. |
| Input access | Both `test` commands pass. The shell exits with an error on either failed check because it runs with `-e`. |
| Host output | The last command prints `3`. The file `output/count.txt` remains on the host after the program exits. |

The shell inside the sandbox handles the `>` redirection. If you redirect the output of Nautilite itself, the host shell opens the file and the example no longer tests write access inside the sandbox.

### 4. Add cgroup v2 limits

The full configuration allows **256 MiB** of memory, **50% of one CPU** and **16 tasks**.
With these limits, Nautilite creates a group for each run under `/sys/fs/cgroup/nautilite`. The parent directory must already exist.

```bash
cat /sys/fs/cgroup/nautilite/cgroup.subtree_control
```

If the list includes `cpu`, `memory` and `pids`, repeat the check with the full configuration. Here `sudo` gives Nautilite the permissions to create namespaces, mounts and a cgroup. The command runs with the UID and GID from the file you prepared.

```bash
sudo "$nt" -c "$demo/full.toml" --stats \
    /bin/sh -eu -c "$check" sh "$demo" && cat "$demo/output/count.txt"
```

<details>
<summary>Prepare a parent cgroup on a test machine</summary>

On a cgroup v2 host, check which controllers are enabled for child groups. If a service manager owns the hierarchy, ask the administrator to allocate the subtree.

```bash
cat /sys/fs/cgroup/cgroup.subtree_control
```

If all three controllers are already enabled at the root and the `nautilite` directory does not exist, an administrator can create a dedicated empty group.

```bash
sudo mkdir /sys/fs/cgroup/nautilite
echo '+cpu +memory +pids' | sudo tee /sys/fs/cgroup/nautilite/cgroup.subtree_control
```

See the [kernel documentation on controllers and delegation](https://docs.kernel.org/admin-guide/cgroup-v2.html#controlling-controllers).

</details>

## Configuration

All five [TOML sections](examples/full.toml) are optional. The [parser](src/cli/config.c) checks key names, value types and conflicting rules before launch.

### Namespaces

Every flag in `[namespaces]` defaults to `false`.

| Key | Effect when set to `true` |
|---|---|
| `pid` | Separate process IDs and a private `/proc`. Nautilite creates a mount namespace for this automatically. |
| `mnt` | Mount changes stay inside the sandbox. The `[filesystem]` section controls file visibility. |
| `net` | A separate network stack without the host's network interfaces. |
| `uts` | Separate hostname and NIS domain name, initially copied from the host. |

### Filesystem

The `[filesystem]` section requires **explicit `namespaces.mnt = true`**, even with `pid = true`.
An empty section creates a new root. Omitting the section preserves the host root.

```toml
[namespaces]
mnt = true

[filesystem]
readonly = ["~/nautilite-demo/input"]
deny = ["~/nautilite-demo/input/private"]
allow = ["~/nautilite-demo/output"]
noexec = ["~/nautilite-demo/output"]
tmpfs = ["/tmp"]
```

| Rule | Effect |
|---|---|
| `readonly` | Mount a host directory read-only. |
| `deny` | Cover a directory with an inaccessible mount. |
| `allow` | Mount a host directory with the user's normal permissions. Changes persist. |
| `noexec` | Prevent direct execution of files. An interpreter can still read and run a readable script. |
| `tmpfs` | Create an empty, temporary directory. Its contents disappear when the mount is released. |

<details>
<summary>Path syntax and rule combinations</summary>

- Use absolute paths or the `~/` prefix. With `sudo`, Nautilite uses the invoking user's home directory. Paths with `.` or `..` components, repeated slashes or a trailing slash are rejected.
- Host directories for `allow` and `readonly` must exist. Their paths cannot contain symbolic links. Nested mount points inside these host directories must also exist in advance.
- Combine `noexec` with `allow`, `readonly` or `tmpfs` on the same path. No rule may appear beneath `deny`. An `allow` rule cannot appear beneath `readonly`.
- Where present, Nautilite mounts `/usr`, `/bin`, `/sbin`, `/lib` and `/lib64` read-only, preserving system symlinks. These paths, `/proc`, `/.old_root` and their descendants are reserved. Nautilite mounts `/proc` in the new root when `pid = true`.
- Nautilite restores the original working directory if it is accessible in the new root. Otherwise an absolute executable path works from `/` and a relative path fails.

</details>

### Resources

Use positive integers in `[limits]`. Omit a key to disable its limit.

| Key | Meaning | Mechanism |
|---|---|---|
| `timeout_ms` | Milliseconds since launch, including child setup and waiting | `CLOCK_MONOTONIC` |
| `memory_bytes` | Group memory in bytes | `memory.max` |
| `cpu_percent` | `100` represents one CPU. At `50`, the group gets 50 ms per 100 ms period | `cpu.max` |
| `pids_max` | Task count, including threads. With `pid = true`, allow at least two slots for init and the command | `pids.max` |

### Environment and identity

`[environment]` defines the complete environment of the program. Values must be strings. For example, `PATH = "/usr/bin:/bin"` lets the shell find `wc`.

Set both `uid` and `gid` in `[security]` to positive integers. The default is the current user's identity. When running as root, the CLI requires explicit IDs or both `SUDO_UID` and `SUDO_GID`.

## Command line

```text
nautilite [options] [--] program [arguments...]
```

| Option | Action |
|---|---|
| `-c FILE`, `--config FILE` | Load one TOML file. |
| `-s`, `--stats` | Print statistics to stderr, leaving stdout for the program. |
| `-h`, `--help` | Show help. |
| `--` | End option parsing for Nautilite. |

Pass a program path such as `/bin/ls` or `./main`. Nautilite calls `execve` without searching `PATH`. Everything after the path goes to the program, including its own flags.

### Exit codes and statistics

Nautilite returns the program's exit code on normal termination. For a signal, it returns `128 + signal number`, such as `143` for `SIGTERM`.

| CLI code | Cause |
|---|---|
| `2` | Invalid arguments or configuration parsing error |
| `124` | Timeout |
| `125` | Setup, supervision or cleanup error |
| `126` | Execution failed, for example due to permissions or file format |
| `127` | Executable or interpreter not found |

The program can return any of these codes itself. Check stderr for diagnostics when a launch fails.

`--stats` reports wall time (`Elapsed`), user plus system CPU time (`CPU time`), peak resident memory in KiB (`Peak RSS`) and the final status (`Exit code`). RSS comes from `wait4` and does not measure the aggregate memory peak of the entire cgroup.

## Architecture

The [CLI](src/cli/main.c) parses arguments and TOML, builds `nautilite_options` and translates the result into an exit code.
The [library](src/core/runtime.c) manages processes and resources. Its C interface works independently of the TOML parser.

```mermaid
flowchart TD
    A["CLI and TOML"] --> C["nautilite_run"]
    B["C application"] --> C
    C --> D["Error pipe and optional cgroup"]
    D --> E["clone3"]
    E -->|Parent| F["Signals, timeout and wait4"]
    E -->|Child| G["Mounts and privilege drop"]
    G --> H{"pid = true?"}
    H -->|No| I["execve"]
    H -->|Yes| J["PID 1 supervises children"]
    J -->|fork| K["PID 2 calls execve"]
    F --> L["Result and cleanup"]
```

### Why setup order matters

1. **Apply limits before creating the process.** The [cgroup module](src/core/cgroup.c) configures `container-<PID>` when a CPU, memory or task limit is set. `CLONE_INTO_CGROUP` places the child in that group at creation, eliminating any window to run outside the limits.
2. **Mount before dropping privileges.** The [filesystem module](src/core/filesystem.c) builds a root on `tmpfs`, applies parent rules before nested rules and switches roots with `pivot_root`, then detaches the old root. In the example, it mounts `input` before masking `input/private`.
3. **Drop privileges before execution.** The [security module](src/core/security.c) sets `no_new_privs`, selects the GID and UID and clears process capabilities. File descriptors starting at 3 close on successful `execve`.

### Who manages descendants

With `pid = false`, the child calls `execve` directly. With `pid = true`, the child becomes PID 1 and calls `fork` to create the command as PID 2. PID 1 forwards signals and reaps adopted children. When PID 1 exits, the kernel terminates the remaining processes in that PID namespace.

The [parent](src/core/process.c) handles `SIGHUP`, `SIGINT`, `SIGQUIT` and `SIGTERM`, and monitors completion with `SIGCHLD` and `wait4`. On timeout it sends `SIGKILL` to PID 1 or to the command's dedicated process group. After the run it removes the temporary directory and the cgroup. If the cgroup is busy, it uses `cgroup.kill` and retries removal.

### Distinguishing launch errors from exit codes

If `execve` cannot find a file, the CLI returns `127`. A successful launch of `/bin/sh -c 'exit 127'` produces the same code.
An [error pipe](src/core/error_pipe.c) with `O_CLOEXEC` distinguishes the two. On failure, the child writes the stage and `errno` to the pipe. On success, the kernel closes the command's write descriptor. The library receives the termination status separately from launch errors.

### Isolation boundaries

- Nautilite shares the host kernel and installs no seccomp syscall filter. Avoid relying on it as the sole security boundary for hostile code.
- Without a PID namespace or a cgroup, descendants that leave the command's process group may survive a timeout.
- Use only trusted configurations with `sudo`. An `allow` rule exposes actual host data, and the shell may have opened files for the standard streams before launch.

## C library

The [public header](include/nautilite/nautilite.h) declares a synchronous call. The [complete example](examples/run.c) gives the program one second to finish.

```c
int nautilite_run(const char* path, char* const argv[],
                  const struct nautilite_options* options,
                  struct nautilite_result* result);
```

| Return value | How to handle it |
|---|---|
| `0` | Check `result.timed_out` first. Then use `result.type` to interpret `result.value` as an exit code (`TERMINATION_EXITED`) or signal number (`TERMINATION_SIGNALED`). |
| `-1` | Save `errno`. The stage in `result.failure` is `NAUTILITE_SETUP`, `NAUTILITE_EXEC` or `NAUTILITE_RUNTIME`. The library may supply more information in `result.detail`. |

Zero-initialize `options`. In C, zero disables a limit and the TOML key `memory_bytes` maps to `limits.ram_size_max`.
Pass the program path as `argv[0]` and terminate the array with `NULL`. The caller owns all strings and arrays for the duration of the call.
Set `security.set_identity = true` to apply a specific UID and GID from C. Only the CLI reads `SUDO_UID` and `SUDO_GID`.

The function temporarily changes process-wide signal handlers, so avoid concurrent calls from the same process.

```bash
gcc -std=c17 -Iinclude examples/run.c build/gcc-Release/libnautilite.a -o build/run
./build/run /bin/echo "Hello"
./build/run /bin/sleep 5
echo "$?"
```

The first run prints `Hello`. The second returns `124` after one second. The C example maps all library errors to `125`. The CLI distinguishes codes `125–127`.

## Tests

[CI](.github/workflows/ci.yml) builds Debug and Release with both GCC and Clang. Use the following targets for local checks.

| Command | Coverage | Dependencies |
|---|---|---|
| `make test-smoke` | Four basic launch scenarios | CTest, cmocka |
| `make test` | [Component tests](tests/component) for processes, configuration, setup failures and cgroups | CTest, cmocka |
| `make test-integration` | [Integration tests](tests/integration) of the built CLI, including privileges, signals and isolation | Python 3, pytest, util-linux |
| `make test-sanitize` | Component tests with ASan, LSan and UBSan | cmocka and sanitizer runtimes |
| `make format-check` | Source formatting | clang-format |
| `make lint` | Static analysis | Clang, clang-tidy |

Run tests as a regular user. On Ubuntu, install `libcmocka-dev`, `python3-pytest` and `util-linux` for the two main suites.
If namespace creation is restricted or the Nautilite group is not writable, pytest marks the affected checks as `SKIPPED` and prints the reason.

## Troubleshooting

| Message or symptom | What to check |
|---|---|
| `clone3: Function not implemented` | Kernel support for `clone3` and the outer container's syscall policy. |
| `unshare failed: Operation not permitted` | Whether the host permits user namespaces. The quick start works without `unshare`. |
| `create cgroup` or `configure cgroup` | Parent directory, write permissions and [enabled controllers](#4-add-cgroup-v2-limits). |
| `child setup failed: bind mount` | Host directories must exist, paths must be free of symlinks and `mount_setattr` must be available. |
| `execve` reports `No such file or directory` | Check that the program, script interpreter and ELF loader are visible inside the sandbox. Try an absolute path. |

References · [PID namespaces](https://man7.org/linux/man-pages/man7/pid_namespaces.7.html) · [mount_setattr](https://man7.org/linux/man-pages/man2/mount_setattr.2.html) · [close_range](https://man7.org/linux/man-pages/man2/close_range.2.html) · [cgroup v2](https://docs.kernel.org/admin-guide/cgroup-v2.html)
