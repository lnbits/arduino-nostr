#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
if [ "$(uname)" = Darwin ] && command -v brew >/dev/null; then
  export OPENSSL_ROOT_DIR="${OPENSSL_ROOT_DIR:-$(brew --prefix openssl@3)}"
  export OPENSSL="$OPENSSL_ROOT_DIR/bin/openssl"
fi
if [ ! -d tests/relay/node_modules/nostr-tools ]; then
  npm ci --prefix tests/relay --ignore-scripts --no-audit --no-fund
fi
dir="${BUILD_DIR:-build}"
cmake -S . -B "$dir" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DNOSTR_SANITIZE=ON \
  -DNOSTR_ENABLE_NIP04="${LEGACY:-OFF}" -DNOSTR_COVERAGE="${COVERAGE:-OFF}" \
  -DNOSTR_TEST_MBEDTLS="${TEST_MBEDTLS:-OFF}"
cmake --build "$dir" --parallel 6
if [ "${COVERAGE:-OFF}" = ON ]; then
  # Merge exactly this run, including child processes started by the relay.
  profiles=$(mktemp -d "$(cd "$dir" && pwd)/profiles.XXXXXXXX")
  export LLVM_PROFILE_FILE="$profiles/%p-%m.profraw"
fi
ctest --test-dir "$dir" --output-on-failure
if [ "${COVERAGE:-OFF}" = ON ]; then
  llvm() {
    if [ "$(uname)" = Darwin ]; then xcrun "$@"; else "$@"; fi
  }
  llvm llvm-profdata merge -sparse "$profiles"/*.profraw -o "$dir/coverage.profdata"
  llvm llvm-cov report "$dir/unit" -object "$dir/sim" -object "$dir/interop" -object "$dir/telemetry" \
    -object "$dir/private_messages" \
    -instr-profile="$dir/coverage.profdata" -ignore-filename-regex='secp/|tests/|examples/|/usr/|/opt/|Xcode' \
    > "$dir/coverage.txt"
  cat "$dir/coverage.txt"
fi
