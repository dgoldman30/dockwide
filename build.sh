#!/bin/zsh -f
# Test the hub code on a simulated dock, then compile everything in parallel.
cd "${0:A:h}" || exit 1
export PATH=/usr/bin:/bin:/usr/sbin:/sbin
W=(-O2 -Wall -Wextra -Wconversion -Wformat=2 -Werror -Wno-deprecated-declarations -fstack-protector-strong -D_FORTIFY_SOURCE=2)
pids=()
( T=$(mktemp -d) && trap 'rm -rf "$T"' EXIT && clang $W[2,-2] -g -fsanitize=address,undefined tests/fake_hub_test.c -o $T/test && $T/test ) & pids+=($!)
clang $W src/docksplit.c -o docksplit -framework IOKit -framework CoreFoundation & pids+=($!)
clang $W src/modes.c -o modes -framework ApplicationServices -F/System/Library/PrivateFrameworks -framework SkyLight & pids+=($!)
[[ "$(uname -m)" != arm64 ]] || { clang $W src/edid.c -o edid -framework IOKit -framework CoreFoundation & pids+=($!) }
swiftc -O -warnings-as-errors src/menubar.swift -o menubar & pids+=($!)
failed=0
for p in $pids; do wait $p || failed=1; done
(( failed )) && { echo "Build failed."; exit 1; }
echo built
