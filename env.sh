# source this:  . ./env.sh      works in bash AND dash (the sandbox's /bin/sh). Everything is relative to this file; nothing is hard-coded.
# dash cannot tell where a sourced file lives: there, run it from the kit directory, or set KIT first.
if [ -n "${BASH_VERSION:-}" ]; then eval '_kp=${BASH_SOURCE[0]}'; KIT=$(cd "$(dirname "$_kp")" && pwd)
elif [ -n "${KIT:-}" ] && [ -f "$KIT/env.sh" ]; then :
elif [ -f ./env.sh ]; then KIT=$(pwd)
else echo "env.sh: not bash - cd into the kit directory or export KIT=/path/to/lowland-port-kit first" >&2; return 1 2>/dev/null || exit 1; fi
export KIT SYSROOT=$KIT/sysroot DEPS=$KIT/deps
export PATH=$KIT/bin:$PATH LD_LIBRARY_PATH=$KIT/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
export WASM_MAX_MEMORY=${WASM_MAX_MEMORY:-268435456}   # bytes; python used 1073741824 (1 GiB)
