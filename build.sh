#!/bin/bash
set -e
cd "$(dirname "$0")"

gcc -Wall -Wextra collector.c   -o collector
gcc -Wall -Wextra receiver.c    -o receiver
gcc -Wall -Wextra fake_device.c -o fake_device

echo "编译完成: collector / receiver / fake_device"
