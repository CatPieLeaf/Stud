#!/bin/sh
# Usage: tools/retry.sh COMMAND [ARG...]
# Runs a command that needs the network until it works, waiting longer after each
# failure, about four minutes in all. The command must be safe to run again.
for wait in 15 30 60 120; do
    "$@" && exit 0
    echo "::warning::$1 failed, trying again in $wait seconds" >&2
    sleep "$wait"
done
exec "$@"
