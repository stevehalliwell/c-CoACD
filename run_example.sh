#!/usr/bin/env bash
set -euo pipefail

cli=./zig-out/bin/main
if [[ ! -x $cli && -x $cli.exe ]]; then cli+=.exe; fi
if [[ ! -x $cli ]]; then
  printf 'Build CoACD first: zig build --release=fast\n' >&2
  exit 1
fi
mkdir -p outputs
"$cli" -i examples/SnowFlake.obj -o outputs/SnowFlake_cvx.wrl -pm off -t 0.02
"$cli" -i examples/Octocat-v2.obj -o outputs/Octocat-v2_cvx.wrl -pm off -t 0.05