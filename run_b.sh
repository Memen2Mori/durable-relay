#!/bin/bash
set -u
cd "$(dirname "$0")"

INTERVAL=${1:-1}        # 默认 1ms = 1000 行/秒

pkill -x collector 2>/dev/null || true
pkill -x receiver    2>/dev/null || true
pkill -x fake_device 2>/dev/null || true
rm -f data.txt pending.log /tmp/recv.log /tmp/collector.log

./fake_device "$INTERVAL" > /tmp/fake.out 2>&1 &
sleep 0.5
stdbuf -oL ./receiver > /tmp/recv.log 2>&1 &
RECV_PID=$!
sleep 0.5
./collector > /tmp/collector.log 2>&1 &
COLL_PID=$!

echo "=== 场景 B：高负载（间隔 ${INTERVAL}ms ≈ $((1000/INTERVAL)) 行/秒）==="
echo "观察 30 秒内滞后是否持续增长..."

for t in 5 10 20 30; do
    sleep $((t==5 ? 5 : (t==10 ? 5 : (t==20 ? 10 : 10))))
    DEV=$(tail -1 data.txt 2>/dev/null | cut -d, -f1)
    RCV=$(tail -1 /tmp/recv.log 2>/dev/null | cut -d, -f1)
    if [[ "$DEV" =~ ^[0-9]+$ && "$RCV" =~ ^[0-9]+$ ]]; then
        echo "t=${t}s  DEV=$DEV  RCV=$RCV  滞后=$((DEV-RCV))"
    else
        echo "t=${t}s  DEV='$DEV' RCV='$RCV' (数据不足)"
    fi
done

CPU=$(top -b -n 2 -d 1 -p "$COLL_PID" | awk '/collector/ {print $9}' | tail -1)
RSS=$(awk '/VmRSS/ {print $2" "$3}' /proc/$COLL_PID/status)
echo "CPU=${CPU}%  RSS=${RSS}"

kill "$COLL_PID" "$RECV_PID" 2>/dev/null || true
pkill -x fake_device 2>/dev/null || true
