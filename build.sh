#!/bin/bash
set -e
cd "$(dirname "$0")"

gcc -Wall -Wextra src/main.c src/config.c src/logger.c src/net.c src/pending.c src/io.c -o collector
gcc -Wall -Wextra tools/receiver.c    -o receiver
gcc -Wall -Wextra tools/fake_device.c -o fake_device

echo "编译完成: collector / receiver / fake_device"
