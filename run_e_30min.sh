#!/bin/bash
set -u
cd "$(dirname "$0")"

DUR=${1:-1800}      # 断线秒数，默认 30 分钟

pkill -x collector 2>/dev/null || true
pkill -x receiver    2>/dev/null || true
pkill -x fake_device 2>/dev/null || true
rm -f data.txt pending.log /tmp/recv.log /tmp/collector.log

./fake_device > /tmp/fake.out 2>&1 &
sleep 0.5
stdbuf -oL ./receiver > /tmp/recv.log 2>&1 &
RECV_PID=$!
sleep 0.5
./collector > /tmp/collector.log 2>&1 &
COLL_PID=$!
sleep 5

echo "断开 receiver，持续 ${DUR} 秒..."
kill "$RECV_PID" 2>/dev/null || true
sleep "$DUR"

LINES_E=$(wc -l < pending.log)
SIZE_E=$(stat -c %s pending.log)
DEV_E=$(tail -1 data.txt | cut -d, -f1)
echo "断线期: pending=${LINES_E} 行 / ${SIZE_E} 字节; 设备已产 ${DEV_E} 行"

echo "恢复 receiver，开始补发..."
stdbuf -oL ./receiver > /tmp/recv3.log 2>&1 &
RECV2_PID=$!

BEFORE=$(grep -c "重连成功" /tmp/collector.log 2>/dev/null || true)
BEFORE=${BEFORE:-0}
for i in $(seq 1 200); do
    NOW=$(grep -c "重连成功" /tmp/collector.log 2>/dev/null || true)
    NOW=${NOW:-0}
    [ "$NOW" -gt "$BEFORE" ] && break
    sleep 0.05
done

T0=$(date +%s.%N)
for i in $(seq 1 6000); do
    [ -s pending.log ] || break
    sleep 0.01
done
T1=$(date +%s.%N)

LINES_R=$(wc -l < /tmp/recv3.log)
python3 - "$T0" "$T1" "$LINES_E" "$SIZE_E" "$LINES_R" "$DEV_E" <<'PY'
import sys
t0,t1,n,size,recv,dev = float(sys.argv[1]),float(sys.argv[2]),int(sys.argv[3]),int(sys.argv[4]),int(sys.argv[5]),int(sys.argv[6])
dt=t1-t0
print("补发耗时: %.2f s" % dt)
print("补发吞吐: %.0f 行/秒" % (n/dt if dt>0 else 0))
print("数据完整性: receiver 收到 %d 行 / 设备产生 %d 行" % (recv, dev))
print("差异: %d 行" % (dev-recv))
PY

kill "$COLL_PID" "$RECV2_PID" 2>/dev/null || true
pkill -x fake_device 2>/dev/null || true
