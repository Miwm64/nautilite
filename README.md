# Nautilite

[![CI](https://github.com/Miwm64/nautilite/actions/workflows/ci.yml/badge.svg)](https://github.com/Miwm64/nautilite/actions/workflows/ci.yml)

A simple sandbox project allowing process isolation

## CI
- This project uses CI that runs in GitHub Actions.

## Building

Build with default settings:

```bash
make
```

### Build type

```bash
make BUILD_TYPE=Debug
make BUILD_TYPE=Release
```

### Compiler selection

```bash
make CC=gcc
make CC=clang
```

### Custom build

```bash
make CC=clang BUILD_TYPE=Release WARNINGS_AS_ERRORS=ON
```

Build artifacts are stored in `build/<compiler>-<build_type>/`.

## Running

```bash
make run ARGS="/bin/ls -la"
make run CC=clang BUILD_TYPE=Release ARGS="/bin/echo hello"
```

## Build options

| Variable | Description | Values |
|---|---|---|
| `CC` | C compiler | `gcc`, `clang`, `cc` |
| `BUILD_TYPE` | CMake build type | `Debug`, `Release` |
| `WARNINGS_AS_ERRORS` | Treat warnings as errors | `ON`, `OFF` |
| `ARGS` | Arguments passed to Nautilite | Any valid arguments |

## Testing

Tests require cmocka.

```bash
make test           # All component tests
make test-smoke     # Smoke tests only
make test-sanitize  # All tests with ASan, LSan and UBSan
```

## Development

| Command | Description |
|---|---|
| `make clean` | Remove build artifacts |
| `make format` | Format source files |
| `make format-check` | Check code formatting |
| `make lint` | Run static analysis |
