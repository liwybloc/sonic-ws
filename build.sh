#!/usr/bin/env bash
# Copyright (c) 2026 Lily (liwybloc)
#
# Licensed for personal, non-commercial use only. Commercial use, redistribution, sublicensing, sale, rental, lease,
# or inclusion in a paid product or service is prohibited without prior
# written permission from the copyright holder.
#
# See the LICENSE file in the project root for the full license terms.
#
# License-Identifier: LicenseRef-Lily-Personal-NonCommercial-2026


set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CORE="$ROOT/projects/core"
RUST="$ROOT/projects/rust"
TS="$ROOT/projects/ts"
PY="$ROOT/projects/py"
GO="$ROOT/projects/go"
GO_WASM="$GO/internal/core/core.wasm"
CPP="$ROOT/projects/c_cpp"

python_for_tests() {
    local candidate

    if [[ -n "${SONICWS_PYTHON:-}" ]]; then
        if ! "$SONICWS_PYTHON" -c 'import wasmtime, websockets' >/dev/null 2>&1; then
            printf 'SONICWS_PYTHON does not provide wasmtime and websockets: %s\n' "$SONICWS_PYTHON" >&2
            exit 1
        fi
        printf '%s\n' "$SONICWS_PYTHON"
        return
    fi

    for candidate in \
        "${VIRTUAL_ENV:+$VIRTUAL_ENV/bin/python}" \
        "$PY/venv-sonic-ws/bin/python" \
        "$(command -v python3 2>/dev/null || true)"
    do
        if [[ -n "$candidate" && -x "$candidate" ]] \
            && "$candidate" -c 'import wasmtime, websockets' >/dev/null 2>&1
        then
            printf '%s\n' "$candidate"
            return
        fi
    done

    cat >&2 <<EOF
Python test dependencies are unavailable.
Create/install the project environment with:
  python3 -m venv "$PY/venv-sonic-ws"
  "$PY/venv-sonic-ws/bin/python" -m pip install -e "$PY"
Or set SONICWS_PYTHON to an interpreter containing wasmtime and websockets.
EOF
    exit 1
}

usage() {
    cat <<'EOF'
Usage: ./build.sh <command>

Build commands:
  all          Build Rust, TypeScript/Node/browser, Python, and Go artifacts
  rust         Build the Rust codec core and native Rust runtime
  core         Build only the shared Rust codec core
  rust-runtime Build only the native Rust client/server package
  ts           Build the complete TypeScript package and browser bundle
  node         Build the Node distribution and Node WASM fallback
  web          Build the browser JavaScript and WASM bundle
  py           Build the Python wheel and source distribution
  py-wheel     Build only the Python wheel
  py-sdist     Build only the self-contained Python source distribution
  go           Build the Go codec and package
  go-core      Rebuild the embedded Go WASM codec
  cpp          Build the C++ implementation using CMake

Test and packaging commands:
  test         Run Rust, Node, browser, Python, and Go tests
  test-rust    Run the Rust test suite
  test-node    Run the Node end-to-end suite
  test-web     Run the browser/WASM end-to-end suite
  test-py      Run Python codec, parity, integration, and runtime tests
  test-go      Run the Go tests
  test-cpp     Run the C/C++ native test suite
  test_compat  Run one compatibility peer (language plus --host or --client)
  conformance  Run the shared Node, Python, and Go golden-vector corpus
  pack-node    Build and create the npm tarball
  benchmark    Build and run the reproducible codec benchmark suite
  check        Run non-networked static checks
  help         Show this message
EOF
}

build_core() {
    cargo build --release --manifest-path "$CORE/Cargo.toml"
}

build_rust_runtime() {
    cargo build --release --manifest-path "$RUST/Cargo.toml"
}

build_rust() {
    build_core
    build_rust_runtime
}

build_ts() {
    (cd "$TS" && npm run build)
}

build_node() {
    (cd "$TS" && npm run build_node)
}

build_web() {
    (cd "$TS" && npm run build_web)
}

build_python() {
    python3 -m build --no-isolation --wheel --sdist "$PY"
}

build_python_wheel() {
    python3 -m build --no-isolation --wheel "$PY"
}

build_python_sdist() {
    python3 -m build --no-isolation --sdist "$PY"
}

build_go_core() {
    cargo build --release --locked --target wasm32-unknown-unknown --features python --manifest-path "$CORE/Cargo.toml"
    install -m 0644 "$CORE/target/wasm32-unknown-unknown/release/sonic_ws_core.wasm" "$GO_WASM"
}

build_go() {
    build_go_core
    (cd "$GO" && go build ./...)
}

build_cpp() {
    cmake -S "$CPP" -B "$CPP/build" -DCMAKE_BUILD_TYPE=Release
    cmake --build "$CPP/build" --config Release --parallel
}

test_rust() {
    cargo test --manifest-path "$CORE/Cargo.toml"
    cargo test --manifest-path "$RUST/Cargo.toml"
}

test_node() {
    (cd "$TS" && npm run test_node)
}

test_web() {
    (cd "$TS" && npm run test_web)
}

test_go() {
    (cd "$GO" && go test ./...)
}

test_cpp() {
    cmake -S "$CPP" -B "$CPP/build" \
        -DCMAKE_BUILD_TYPE=Release \
        -DSONIC_WS_BUILD_TESTS=ON

    cmake --build "$CPP/build" --config Release --parallel

    ctest --test-dir "$CPP/build" --output-on-failure
}

test_python() {
    local python
    python="$(python_for_tests)"
    export PYTHONPATH="$PY/src${PYTHONPATH:+:$PYTHONPATH}"
    "$python" "$PY/tests/test_codec.py"
    "$python" "$PY/tests/test_parity.py"
    "$python" "$PY/tests/test_conformance.py"
    "$python" -m unittest "$PY/tests/test_features.py" -v
    "$python" -m unittest "$PY/tests/test_security.py" -v
    "$python" -u "$PY/tests/test_integration.py"
    "$python" -u "$PY/tests/test_runtime.py"
}

test_conformance() {
    local python
    python="$(python_for_tests)"
    (cd "$TS" && npm run test_conformance)
    export PYTHONPATH="$PY/src${PYTHONPATH:+:$PYTHONPATH}"
    "$python" "$PY/tests/test_conformance.py"
    (cd "$GO" && go test -run '^TestGoldenVectors$' .)
}

test_compat() {
    local language="${1:-}"
    if [[ -z "$language" ]]; then
        printf 'Usage: ./build.sh test_compat <python|rust|typescript|go> <--host|--client>\n' >&2
        exit 2
    fi
    shift

    case "$language" in
        python|py)
            local python
            python="$(python_for_tests)"
            export PYTHONPATH="$PY/src${PYTHONPATH:+:$PYTHONPATH}"
            "$python" -u "$PY/tests/test_compat.py" "$@"
            ;;
        rust|rs)
            cargo run --manifest-path "$RUST/Cargo.toml" --bin test_compat -- "$@"
            ;;
        typescript|ts|node)
            build_node
            node "$TS/tests/test_compat.mjs" "$@"
            ;;
        go|golang)
            (cd "$GO" && go run ./cmd/test_compat "$@")
            ;;
        *)
            printf 'Unknown compatibility implementation: %s\n' "$language" >&2
            printf 'Expected python, rust, typescript, or go.\n' >&2
            exit 2
            ;;
    esac
}

static_checks() {
    cargo check --manifest-path "$CORE/Cargo.toml"
    cargo check --manifest-path "$RUST/Cargo.toml"
    (cd "$TS" && npx tsc --noEmit)
    python3 -m compileall -q "$PY/src" "$PY/tests"
    (cd "$GO" && go vet ./...)

    cmake -S "$CPP" -B "$CPP/build-check" \
        -DCMAKE_BUILD_TYPE=Debug \
        -DSONIC_WS_BUILD_TESTS=ON
    cmake --build "$CPP/build-check" --parallel
}

command="${1:-help}"

case "$command" in
    all)
        build_rust
        build_ts
        build_python
        build_go
        build_cpp
        ;;
    rust)
        build_rust
        ;;
    core)
        build_core
        ;;
    rust-runtime)
        build_rust_runtime
        ;;
    ts)
        build_ts
        ;;
    node|ts-node)
        build_node
        ;;
    web|ts-web)
        build_web
        ;;
    py|python)
        build_python
        ;;
    py-wheel)
        build_python_wheel
        ;;
    py-sdist)
        build_python_sdist
        ;;
    go)
        build_go
        ;;
    go-core)
        build_go_core
        ;;
    cpp|c++|cxx)
        build_cpp
        ;;
    test)
        test_rust
        test_node
        test_web
        test_python
        test_go
        test_cpp
        ;;
    test-rust)
        test_rust
        ;;
    test-node)
        test_node
        ;;
    test-web)
        test_web
        ;;
    test-py)
        test_python
        ;;
    test-go)
        test_go
        ;;
    test-cpp)
        test_cpp
        ;;
    test_compat|test-compat)
        shift
        test_compat "$@"
        ;;
    conformance)
        test_conformance
        ;;
    pack-node)
        (cd "$TS" && npm pack)
        ;;
    benchmark)
        (cd "$TS" && npm run benchmark)
        ;;
    check)
        static_checks
        ;;
    help|-h|--help)
        usage
        ;;
    *)
        printf 'Unknown command: %s\n\n' "$command" >&2
        usage >&2
        exit 2
        ;;
esac
