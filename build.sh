#!/bin/zsh
# Compile everything in parallel.
cd "${0:A:h}"
F=(-framework IOKit -framework CoreGraphics -framework CoreFoundation)
pids=()
clang -w src/docksplit.c -o docksplit $F & pids+=($!)
clang -w src/probe.c -o probe $F & pids+=($!)
clang -w src/modes.c -o modes -framework CoreGraphics -F/System/Library/PrivateFrameworks -framework SkyLight & pids+=($!)
swiftc -O src/menubar.swift -o menubar & pids+=($!)
for p in $pids; do wait $p || { echo "Build failed. Are the Xcode Command Line Tools installed?"; exit 1; }; done
echo built
