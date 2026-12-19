# Nautilite

[Русский](README.md) · **English**

[![CI](https://github.com/Miwm64/nautilite/actions/workflows/ci.yml/badge.svg)](https://github.com/Miwm64/nautilite/actions/workflows/ci.yml)

**Nautilite** is a sandbox for running programs on Linux. It consists of a C17 library and a command-line tool.
A single TOML file controls which directories a program can see, whether it has network access, and how much memory and time it can use.

[Quick start](#quick-start) · [Full example](#full-example) · [Configuration](#configuration-options) · [Library](#using-the-library) · [Architecture](#architecture) · [Tests](#tests)

**Video demo** · [Watch on Google Drive](https://drive.google.com/file/d/1_GP1kel3sAvLMfs9vjQkUpTouICNrehX/view?usp=sharing) · [Download MP4](demo/demo.mp4)

## Quick start

Building Nautilite requires GCC or Clang with C17 support, CMake 3.25+ and Make. The repository includes [tomlc17](third_party/tomlc17).
Running Nautilite requires a Linux kernel with `clone3` and `close_range` support.

```bash
make CC=gcc BUILD_TYPE=Release
nt=./build/gcc-Release/nautilite
"$nt" --stats /bin/echo "Hello"
```

The `nt` variable holds the path to the executable for all examples below. Running `make` without arguments builds `build/cc-Debug/nautilite` by default.

### First run with a limit

Limit the program to 500 ms with one line of TOML. This requires neither root privileges nor cgroups.

```bash
config=$(mktemp)
echo 'limits.timeout_ms = 500' > "$config"
"$nt" -c "$config" --stats /bin/sleep 10
echo $?
```

Sample output (timing and memory usage vary by system)

```text
nautilite: timed out after 500 ms
Elapsed: 0.500421 s
CPU time: 0.000713 s
Peak RSS: 1536 KiB
Exit code: 124
124
```

`Elapsed` measures the time from process creation to termination, `CPU time` measures time spent on the CPU, and `Peak RSS` is the peak amount of resident memory.
`echo $?` prints the last line.

### Command line

```text
nautilite [options] [--] program [arguments...]
```

| Option | Action |
|---|---|
| `-c FILE`, `--config FILE` | Load a TOML configuration |
| `-s`, `--stats` | Print statistics to `stderr`, leaving `stdout` for the program’s output |
| `-h`, `--help` | Show help |

Specify the path to the program, such as `/bin/ls` or `./main`. Nautilite does not search `PATH`. It passes everything after the path to the program.

**Without a configuration file**, the program sees the host filesystem and network. Limits are disabled and the environment is empty. Nautilite runs the program without root privileges.

## Full example

Suppose a program needs to count the words in a file. It should be able to read the input without modifying it or seeing a private subdirectory. The result should stay on the host, while temporary files should disappear after the program exits.

### 1. Prepare the data

```bash
demo="$HOME/nautilite-demo"
mkdir -p "$demo/input/private" "$demo/output"
echo "one two three" > "$demo/input/text.txt"
id -u
id -g
```

### 2. Define the rules

[`examples/full.toml`](examples/full.toml) contains every supported section and option.
Replace the two `1000` values in `[security]` with the output of `id -u` and `id -g` for your user, respectively.

```toml
[namespaces]
pid = true
mnt = true
net = true
uts = true

[filesystem]
readonly = ["~/nautilite-demo/input"]
deny = ["~/nautilite-demo/input/private"]
allow = ["~/nautilite-demo/output"]
noexec = ["~/nautilite-demo/output"]
tmpfs = ["/tmp"]

[limits]
timeout_ms = 2000
memory_bytes = 268435456
cpu_percent = 50
pids_max = 16

[environment]
PATH = "/usr/bin:/bin"
LANG = "C"

[security]
uid = 1000
gid = 1000
```

The program gets two seconds, 256 MiB of memory and half the CPU time of one core. It can write the result to `output` but cannot run executables from that directory.

### 3. Run the program

The full example requires permission to create namespaces and mount filesystems, as well as cgroups v2 support. If your system lacks the required cgroup, skip to the [example without cgroups](#running-without-cgroups).
Nautilite creates child groups under `/sys/fs/cgroup/nautilite/`. Check that the list of controllers includes `cpu`, `memory` and `pids`.

```bash
cat /sys/fs/cgroup/nautilite/cgroup.subtree_control
sudo "$nt" -c examples/full.toml --stats /bin/sh -c '
    wc -w < "$1/input/text.txt" > "$1/output/count.txt"
' sh "$demo"
cat "$demo/output/count.txt"
```

The file `output/count.txt` on the host will contain `3`. The shell inside the sandbox redirects the output, so writing the file requires the `allow` rule.

### Running without cgroups

If cgroups are not configured, keep only the timeout limit. The following example also removes the explicit user switch. It requires `unshare` from util-linux and permission to create user namespaces.

```bash
sed -E '/^(memory_bytes|cpu_percent|pids_max) =/d; /^\[security\]/,$d' \
    examples/full.toml > "$demo/local.toml"

unshare --map-current-user --keep-caps "$nt" -c "$demo/local.toml" /bin/sh -c '
    echo "PID = $$"
    wc -w < "$1/input/text.txt" > "$1/output/count.txt"
    cat "$1/output/count.txt"
    touch "$1/input/new.txt"
    cat /proc/net/dev
' sh "$demo"
```

The shell prints its PID, `2`, and the word count, `3`. Writing to `input` fails with `Read-only file system`. The only visible network interface is `lo`.

## Configuration options

All sections are optional. Unknown keys, incorrect types and conflicting rules cause an error before the program starts.

### Namespaces — `[namespaces]`

All flags are off by default.

| Flag | What changes when set to `true` |
|---|---|
| `pid` | Processes get their own PID numbering and `/proc`. Nautilite automatically creates a mount namespace for this. |
| `mnt` | Mounts inside the sandbox leave the host’s mount points unchanged. This flag alone does not hide files. |
| `net` | The program gets a separate network stack without the host’s network interfaces. |
| `uts` | The hostname and NIS domain name are isolated. Their initial values match the host’s. |

### Directories — `[filesystem]`

This section requires an explicit `mnt = true`. Even an empty section creates a separate root.
Nautilite mounts system directories containing programs and libraries as read-only. Lists of directories control access to host data.

| Rule | Action |
|---|---|
| `allow` | Mount a host directory with the user’s usual permissions. Changes persist. |
| `readonly` | Mount a directory as read-only. |
| `deny` | Block access to the contents of a directory inside an otherwise accessible tree. |
| `tmpfs` | Create an empty, temporary directory in memory. |
| `noexec` | Prevent direct execution of files. Can be combined with `allow`, `readonly` or `tmpfs`. |

Paths must be absolute or start with `~/`. When run via `sudo`, Nautilite uses the invoking user’s home directory.
You cannot add rules under a `deny` directory or use `allow` to grant write access under a `readonly` directory.

If the original working directory is visible inside the sandbox, Nautilite returns to it. Otherwise, a program specified by an absolute path starts in `/`, and launching by a relative path fails.

### Resources — `[limits]`

Limits must be positive integers. To disable a limit, omit its key.

| Key | Units and purpose | Mechanism |
|---|---|---|
| `timeout_ms` | Elapsed time in milliseconds, including time spent waiting | Parent process timer |
| `memory_bytes` | Memory in bytes | `memory.max` |
| `cpu_percent` | Share of CPU time. 100 corresponds to one core | `cpu.max` |
| `pids_max` | Number of tasks, including threads. Minimum of 2 when `pid = true` | `pids.max` |

### Environment and permissions

- **`[environment]`** defines the program’s environment as pairs of names and string values. The program does not inherit the parent’s environment variables.
- **`[security]`** sets `uid` and `gid` together. Both values must be greater than zero. Without this section, Nautilite uses the current user or, when launched via `sudo`, the values of `SUDO_UID` and `SUDO_GID`.

## Using the library

A C program can pass options directly to `nautilite_run()` without TOML or the command-line tool.
The [`examples/run.c`](examples/run.c) example runs a command with a one-second timeout.

```c
#include <stdio.h>

#include <nautilite/nautilite.h>

int main(int argc, char** argv) {
    if (argc < 2) {
        (void)fprintf(stderr, "Specify the path to the program\n");
        return 2;
    }

    const struct nautilite_options options = {.limits.timeout_ms = 1000};
    struct nautilite_result result;
    if (nautilite_run(argv[1], argv + 1, &options, &result) == -1) {
        perror("nautilite_run");
        return 125;
    }

    if (result.timed_out) {
        return 124;
    }
    return result.type == TERMINATION_SIGNALED ? 128 + result.value : result.value;
}
```

The first argument, `argv[1]`, specifies the program path. Passing `argv + 1` makes that path the first element of the program’s own argument list.

After [building Nautilite](#quick-start), compile and run the example from the project root without `sudo`.

```bash
gcc -std=c17 -Iinclude examples/run.c build/gcc-Release/libnautilite.a -o build/run
./build/run /bin/echo "Hello"
./build/run /bin/sleep 5
echo $?
```

The first command prints `Hello`. Nautilite stops the second after one second, and `echo $?` prints `124`.

## Architecture

The [command-line tool](src/cli/main.c) handles arguments, [TOML parsing](src/cli/config.c) and output.
The [library](src/core) receives a populated `nautilite_options` structure through [`nautilite_run()`](include/nautilite/nautilite.h). A C program can call it without a configuration file.

### Process layout

```text
Nautilite on the host
├── pid = false  →  child process  →  execve  →  program
└── pid = true   →  init process (PID 1)
                    └── fork  →  execve  →  program (PID 2)
```

With `pid = false`, the child process runs the program via `execve` immediately after setting up the sandbox.
With `pid = true`, the child becomes PID 1 and creates another process for the program. This is why the shell in the example gets PID 2.

PID 1 forwards signals to the program, waits for it to exit and reaps orphaned descendants. When PID 1 exits, the kernel terminates the remaining processes in that namespace.

### How a program runs

1. **Preparation.** The [parent process](src/core/runtime.c) validates the options and creates an error pipe. If a memory, CPU or task limit is set, the parent configures a [cgroup](src/core/cgroup.c) in advance. The `CLONE_INTO_CGROUP` flag creates the process directly in that group so the limits apply from the start.
2. **Isolation.** [`clone3`](src/core/process.c) creates the child process in the selected namespaces. With `[filesystem]` present, the child builds a new root on `tmpfs`. It applies [mount rules](src/core/filesystem.c) to parent directories before their children. In the example, it mounts `input` first and then hides `input/private`. After `pivot_root`, it detaches the old root.
3. **Dropping privileges.** Mounting requires additional privileges, so Nautilite [drops privileges](src/core/security.c) after setting up the filesystem. It sets the UID and GID, clears Linux capability sets and uses `no_new_privs` to prevent privilege gains on `execve`. The program inherits only the standard streams.
4. **Supervision.** The [parent process](src/core/process.c) forwards signals and waits for termination using `wait4`. The timeout uses a monotonic clock, so adjusting the system clock does not change the deadline. On timeout, Nautilite sends `SIGKILL` to PID 1 or, without PID isolation, to the command’s process group. Descendants that leave this group may continue running.
5. **Cleanup.** The parent collects the exit status, CPU time and peak RSS, removes the temporary directory and releases the cgroup. If processes remain in the group, Nautilite terminates them via `cgroup.kill` and retries removal.

### Distinguishing launch errors from program errors

A program can return `127` on its own. The command-line tool also returns this code when it cannot find the executable.
To distinguish these cases, the library uses a [separate pipe](src/core/error_pipe.c) with the `O_CLOEXEC` flag.
On failure, the child reports the stage and cause of the error. A successful `execve` automatically closes its end of the pipe.

`nautilite_run()` returns `-1` if launch or supervision fails and `0` if it obtains the program’s result. The result itself is stored in `nautilite_result`.

## Exit codes

The tool returns the program’s exit code or `128 + signal number`. The following codes apply to errors reported by the tool itself.

| Code | Reason |
|---|---|
| `2` | Invalid arguments or configuration |
| `124` | Timeout expired |
| `125` | Sandbox setup or process supervision failed |
| `126` | File found but cannot be executed |
| `127` | Program or interpreter not found |

## Tests

[Component tests](tests/component) use cmocka and CTest. [Integration tests](tests/integration) run the compiled tool using Python 3 and pytest.

```bash
make test              # All component tests
make test-smoke        # Quick launch check
make test-sanitize     # Component tests with ASan, LSan and UBSan
make test-integration  # Test the command-line tool
make format-check      # Check formatting with clang-format
make lint              # Static analysis with clang-tidy
```

The corresponding integration tests are skipped if the user lacks permission to create namespaces or write to the cgroup.
