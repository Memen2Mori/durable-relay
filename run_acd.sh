#!/bin/bash
set -u
cd "$(dirname "$0")"

# ---------- 清理 ----------
pkill -x collector   2>/dev/null || true
pkill -x receiver    2>/dev/null || true
pkill -x fake_device 2>/dev/null || true
rm -f data.txt pending.log /tmp/recv.log /tmp/recv2.log /tmp/collector.log

# ---------- 启动 ----------
./fake_device > /tmp/fake.out 2>&1 &
sleep 0.5
stdbuf -oL ./receiver > /tmp/recv.log 2>&1 &
RECV_PID=$!
sleep 0.5
./collector > /tmp/collector.log 2>&1 &
COLL_PID=$!

sleep 10

# ---------- 场景 A ----------
echo "=== 场景 A：稳态 ==="
CPU=$(top -b -n 2 -d 1 -p "$COLL_PID" | awk '/collector/ {print $9}' | tail -1)
RSS=$(awk '/VmRSS/ {print $2" "$3}' /proc/$COLL_PID/status)

DEV=$(tail -1 data.txt 2>/dev/null | cut -d, -f1)
RCV=$(tail -1 /tmp/recv.log 2>/dev/null | cut -d, -f1)
# NOTE: 两个都必须是数字，否则跳过（避免 $(( )) 报错）
if [[ "$DEV" =~ ^[0-9]+$ && "$RCV" =~ ^[0-9]+$ ]]; then
    LAG=$((DEV - RCV))
    echo "CPU=${CPU}%  RSS=${RSS}  DEV=${DEV} RCV=${RCV} 滞后=${LAG}条≈$((LAG*100))ms"
else
    echo "CPU=${CPU}%  RSS=${RSS}  [滞后无法计算: DEV='$DEV' RCV='$RCV']"
fi

# ---------- 场景 C ----------
echo "=== 场景 C：断线 60 秒 ==="
kill "$RECV_PID" 2>/dev/null || true
sleep 60

LINES_C=$(wc -l < pending.log)
SIZE_C=$(stat -c %s pending.log)
RSS_C=$(awk '/VmRSS/ {print $2" "$3}' /proc/$COLL_PID/status)
CPU_C=$(top -b -n 2 -d 1 -p "$COLL_PID" | awk '/collector/ {print $9}' | tail -1)

echo "pending: ${LINES_C} 行, ${SIZE_C} 字节, 写入速率 $((LINES_C / 60)) 行/秒"
echo "断线期 CPU=${CPU_C}%  RSS=${RSS_C}"

# ---------- 场景 D ----------
echo "=== 场景 D：补发 ==="
BEFORE=$(grep -c "重连成功" /tmp/collector.log 2>/dev/null || true)
BEFORE=${BEFORE:-0}

stdbuf -oL ./receiver > /tmp/recv2.log 2>&1 &
RECV2_PID=$!

# NOTE: 等 collector 真正重连成功（每秒才试一次，最多等 5 秒）
CONNECTED=0
for i in $(seq 1 100); do
    NOW=$(grep -c "重连成功" /tmp/collector.log 2>/dev/null || true)
    NOW=${NOW:-0}
    if [ "$NOW" -gt "$BEFORE" ]; then CONNECTED=1; break; fi
    sleep 0.05
done
if [ "$CONNECTED" -eq 0 ]; then echo "警告: 5 秒内未检测到重连成功"; fi

T0=$(date +%s.%N)

# NOTE: 等 pending.log 清空，最多 30 秒
for i in $(seq 1 3000); do
    [ -s pending.log ] || break
    sleep 0.01
done

T1=$(date +%s.%N)

# NOTE: 变量当参数传给 python，避免嵌套引号
python3 - "$T0" "$T1" "$LINES_C" "$SIZE_C" <<'PY'
import sys
t0, t1, n, size = float(sys.argv[1]), float(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
dt = t1 - t0
if dt <= 0:
    print("补发耗时: 数据异常")
elif n == 0:
    print("补发耗时: %.1f ms（但断线期没有数据？请检查场景 C）" % (dt*1000))
else:
    print("补发耗时: %.1f ms" % (dt*1000))
    print("补发吞吐: %.0f 行/秒, %.1f KB/秒" % (n/dt, size/dt/1024))
PY

# ---------- 收尾 ----------
kill "$COLL_PID" "$RECV2_PID" 2>/dev/null || true
pkill -x fake_device 2>/dev/null || true
