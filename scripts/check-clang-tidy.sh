#!/usr/bin/env bash
set -euo pipefail

build_dir=${1:?usage: bash scripts/check-clang-tidy.sh BUILD_DIR}
cxx=${CLANG_CXX:-clang++}
tidy=${CLANG_TIDY:-clang-tidy}
runner=${RUN_CLANG_TIDY:-run-clang-tidy}

# clang-tidy reads the compilation database without invoking Nix's compiler wrapper.
# Record the wrapper's implicit system headers so analysis sees the same SDK.
cmake_args=()
if [[ -n ${NIX_CC:-} ]]; then
  include_dirs=$("$cxx" -E -v -x c++ /dev/null -o /dev/null 2>&1 |
    awk '/^#include <\.\.\.> search starts here:$/ { active=1; next }
         /^End of search list\.$/ { active=0 }
         active { sub(/^ /, ""); print }')
  test -n "$include_dirs"
  flags=''
  while IFS= read -r dir; do
    flags+=" -isystem $dir"
  done <<< "$include_dirs"
  cmake_args+=(-DCMAKE_CXX_FLAGS="$flags")
fi

cmake -G 'Unix Makefiles' -S . -B "$build_dir" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER="$cxx" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DBUILD_TESTING=ON -DHYPRHEIC_BUILD_SELECTOR=ON "${cmake_args[@]}"
"$tidy" -p "$build_dir" --verify-config src/main.cpp

# Advisory diagnostics are still failures under the project's static analysis policy.
log="$build_dir/clang-tidy.log"
"$runner" -p "$build_dir" -clang-tidy-binary "$tidy" -j "${CLANG_TIDY_JOBS:-2}" 2>&1 | tee "$log"
if grep -qE ':[[:space:]]+(warning|error):' "$log"; then
  printf '%s\n' 'clang-tidy emitted diagnostics; see the log above.' >&2
  exit 1
fi
