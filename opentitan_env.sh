#!/usr/bin/env bash
# OpenTitan Earlgrey / Verilator environment for hw-station-2.
# Usage: source /home/libero/hoanghq5/secure_chip/opentitan_env.sh
# Do NOT run with sudo. This script does not modify Bazel BUILD files.

if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  echo 'ERROR: Run with: source /path/to/opentitan_env.sh' >&2
  exit 1
fi

export SECURE_CHIP_ROOT="${SECURE_CHIP_ROOT:-/home/libero/hoanghq5/secure_chip}"
export OPENTITAN_ROOT="$SECURE_CHIP_ROOT/opentitan"
export OPENTITAN_TOOLS="$SECURE_CHIP_ROOT/tools"
export FTDI_ROOT="$OPENTITAN_TOOLS/libftdi1-install"
export FTDI_LIB="$FTDI_ROOT/lib64"
export VERILATOR_PREFIX="$OPENTITAN_TOOLS/verilator-5.048"
export VERILATOR_ROOT="$VERILATOR_PREFIX/share/verilator"
export SRECORD_ROOT="$OPENTITAN_TOOLS/srecord-install"

# Move a directory to the front without duplicating it on repeated source.
_ot_prepend_unique() {
  local variable="$1" entry="$2" item result="$2"
  local -a entries
  [[ -d "$entry" ]] || return 0
  IFS=: read -r -a entries <<< "${!variable-}"
  for item in "${entries[@]}"; do
    [[ -z "$item" || "$item" == "$entry" ]] || result="$result:$item"
  done
  printf -v "$variable" '%s' "$result"
  export "$variable"
}

_ot_prepend_unique PATH "$SRECORD_ROOT/bin"
_ot_prepend_unique PATH /usr/bin
if [[ -x "$HOME/.local/bin/srec_cat" ]]; then
  export SRECORD_ROOT="$HOME/.local"
  _ot_prepend_unique PATH "$SRECORD_ROOT/bin"
fi
_ot_prepend_unique PATH "$VERILATOR_PREFIX/bin"
_ot_prepend_unique LIBRARY_PATH "$FTDI_LIB"
_ot_prepend_unique LD_LIBRARY_PATH "$FTDI_LIB"
_ot_prepend_unique PKG_CONFIG_PATH "$FTDI_LIB/pkgconfig"

# Prevent GCC from being picked up through /usr/lib64/ccache wrappers.
export CC=/usr/bin/gcc
export CXX=/usr/bin/g++
export CCACHE_DISABLE=1

# If ccache is invoked by nested FuseSoC/make, use writable directories.
export CCACHE_DIR="${CCACHE_DIR:-$HOME/.cache/ccache}"
export CCACHE_TEMPDIR="${CCACHE_TEMPDIR:-$HOME/.cache/ccache-tmp}"
mkdir -p "$CCACHE_DIR" "$CCACHE_TEMPDIR" 2>/dev/null || \
  echo 'WARNING: Cannot create ccache directories; check permissions.' >&2

# Preserve existing RISC-V toolchain paths; do not replace system PATH.
# Clear Bash command lookup cache after PATH updates.
hash -r 2>/dev/null || true

# Bazel loads the sandbox and linker settings from opentitan/.bazelrc-site.
# Use: opentitan_uart_test
opentitan_uart_test() {
  if [[ ! -d "$OPENTITAN_ROOT" ]]; then
    echo "ERROR: OpenTitan directory not found: $OPENTITAN_ROOT" >&2
    return 1
  fi
  (
    cd "$OPENTITAN_ROOT" || exit 1
    ./bazelisk.sh test \
      --test_output=streamed \
      //sw/device/tests:uart_smoketest_sim_verilator \
      "$@"
  )
}

# Quick diagnostic command. Use: opentitan_env_check
opentitan_env_check() {
  echo "OPENTITAN_ROOT=$OPENTITAN_ROOT"
  echo "VERILATOR_ROOT=$VERILATOR_ROOT"
  echo "SRECORD_ROOT=$SRECORD_ROOT"
  echo "FTDI_LIB=$FTDI_LIB"
  echo "CC=$CC; CXX=$CXX; CCACHE_DISABLE=$CCACHE_DISABLE"
  echo "CCACHE_TEMPDIR=$CCACHE_TEMPDIR"
  command -v verilator || true
  verilator --version 2>/dev/null || true
  command -v srec_cat || true
  command -v riscv32-unknown-elf-gcc || true
  command -v riscv64-unknown-elf-gcc || true
  if [[ -d "$OPENTITAN_ROOT" ]]; then
    echo 'OpenTitan directory: OK'
  else
    echo 'WARNING: OpenTitan directory missing'
  fi
  echo 'NOTE: libbfv_decoder.so is a Bazel output, not a global environment variable.'
  echo 'NOTE: sw/host/opentitantool/BUILD must retain its working $$ORIGIN/../../../util RUNPATH configuration.'
}

printf 'OpenTitan environment loaded. Run ./bazelisk.sh from %s\n' "$OPENTITAN_ROOT"


