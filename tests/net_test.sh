#!/bin/sh
# Plays one full network game between two copies of the game on this
# computer: the host on port 5050, the other joins 127.0.0.1, and a medium
# bot plays on each side. Passes if both copies end with the same score.
# Usage:  sh tests/net_test.sh                     (used by make net-test)
#         sh tests/net_test.sh valgrind <options>  (runs the host under valgrind)
cd "$(dirname "$0")/.." || exit 1
out=debugging
rm -f $out/net_host_out.txt $out/net_join_out.txt

# a missing tool (e.g. valgrind not installed) should say so right away
if [ $# -gt 0 ] && ! command -v "$1" > /dev/null 2>&1; then
    echo "FAIL: '$1' is not installed (on Alpine: apk add $1)"
    exit 1
fi

# start the host in the background ("$@" = optional valgrind command)
DOTS_FAST=1 "$@" ./dots < tests/net_host.txt > $out/net_host_out.txt &
host=$!

# join only once the host is listening, or the connection would be refused
i=0
until grep -q "Waiting for the other computer" $out/net_host_out.txt 2>/dev/null; do
    if ! kill -0 $host 2>/dev/null; then        # the host already exited
        echo "FAIL: the host stopped before listening; see $out/net_host_out.txt"
        exit 1
    fi
    i=$((i + 1))
    if [ $i -gt 150 ]; then
        echo "FAIL: the host did not start listening within 30 seconds"
        kill $host 2>/dev/null
        exit 1
    fi
    sleep 0.2
done

DOTS_FAST=1 ./dots < tests/net_join.txt > $out/net_join_out.txt
wait $host

a=$(grep "Final score" $out/net_host_out.txt)
b=$(grep "Final score" $out/net_join_out.txt)
echo "host: $a"
echo "join: $b"
if [ -n "$a" ] && [ "$a" = "$b" ]; then
    echo "PASS: both computers saw the same game"
else
    echo "FAIL: compare $out/net_host_out.txt and $out/net_join_out.txt"
    exit 1
fi
