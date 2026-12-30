#!/bin/sh
# install.sh PACKAGE... -- apt, with short waits and new tries: a slow mirror must not hold up a release.
# Only what is named: the chip compiler's "recommended" packages alone are half a gigabyte.
set -eu
printf 'Acquire::Retries "3";\nAcquire::http::Timeout "20";\nAcquire::https::Timeout "20";\n' |
    sudo tee /etc/apt/apt.conf.d/99release > /dev/null
for i in 1 2 3; do
    if sudo timeout -k 10 60 apt-get update -q && sudo timeout -k 10 200 apt-get install -qy --no-install-recommends "$@"; then
        exit 0
    fi
    echo "try $i failed"
    sudo dpkg --configure -a || true
    sleep 5
done
exit 1
