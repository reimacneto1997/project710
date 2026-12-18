#!/bin/sh
set -eu

cd "$(dirname "$0")"

if [ ! -x ./otserv ]; then
    printf '%s\n' "Server binary not found. Build it first with: make -C brabexia"
    exit 1
fi

exec ./otserv
