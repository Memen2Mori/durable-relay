#!/bin/bash
set -u
cd "$(dirname "$0")"

DURATIONS="${*:-30 600}"

# ---------- 前置检查 ----------
for f in fake_device receiver collector collector.conf; do
    [ -e "./$f" ] || { echo "[错误] 缺少 ./$f，请先在本目录编译"; exit 1; }
done
for f in fake_device receiver collector; do
    [ -x "./$f" ] || { echo "[错误] ./$f 没有执行权限，chmod +x 一下"; exit 1; }
done

if grep -q "补发完成" collector.c; then
    echo "[检查] collector.c 已包含'补发完成'日志"
else
    echo "[警告] collector.c 里没有'补发完成'——补发耗时会测不到"
    echo "        请先给 flush_pending 加 CLOCK_MONOTONIC 计时，重新编译"
    exit 1
fi

# ---------- 清理 ----------
pkill -x collector   2>/dev/null || true
pkill -x receiver    2>/dev/null || true
pkill -x fake_device 2>/dev/null || true
rm -f data.txt pending.log /tmp/recv_*.log /tmp/collector.log /tmp/fake.out

# ---------- 启动 ----------
echo "[1/3] 启动 fake_device"
./fake_device > /tmp/fake.out 2>&1 &
sleep 0.5

echo "[2/3] 启动 receiver"
stdbuf -oL ./receiver > /tmp/recv_0.log 2>&1 &
sleep 0.5

echo "[3/3] 启动 collector"
./collector > /tmp/collector.log 2>&1 &
COLL_PID=$!
sleep 5

# ---------- 逐轮断线测试 ----------
ROUND=0
for D in $DURATIONS; do
    ROUND=$((ROUND+1))
    echo ""
    echo "======== 第 ${ROUND} 轮：断线 ${D} 秒 ========"

    pkill -x receiver 2>/dev/null || true

    echo "  [等待 ${D} 秒，期间无输出是正常的...]"
    sleep "$D"

    LINES=$(wc -l < pending.log 2>/dev/null || echo 0)
    BYTES=$(stat -c %s pending.log 2>/dev/null || echo 0)
    echo "  断线期缓存: ${LINES} 行 / ${BYTES} 字节 (约 $((LINES / D)) 行/秒)"

    BEFORE=$(grep -c "补发完成" /tmp/collector.log 2>/dev/null || true)
    BEFORE=${BEFORE:-0}

    echo "  启动 receiver，补发..."
    stdbuf -oL ./receiver > /tmp/recv_${ROUND}.log 2>&1 &

    OK=0
    for i in $(seq 1 1200); do
        NOW=$(grep -c "补发完成" /tmp/collector.log 2>/dev/null || true)
        NOW=${NOW:-0}
        if [ "$NOW" -gt "$BEFORE" ]; then OK=1; break; fi
        sleep 0.05
    done

    if [ "$OK" -eq 0 ]; then
        echo "  [失败] 60 秒内未看到'补发完成'日志"
    else
        LAST=$(grep "补发完成" /tmp/collector.log | tail -1)
        echo "  ${LAST}"
        FBYTES=$(echo "$LAST" | sed -n 's/.*补发完成: \([0-9]*\) 字节.*/\1/p')
        FMS=$(echo "$LAST" | sed -n 's/.*耗时 \([0-9.]*\) ms.*/\1/p')
        if [ -n "${FMS:-}" ] && [ -n "${FBYTES:-}" ]; then
            python3 -c "
b=$FBYTES; ms=$FMS
if ms > 0:
    print('  补发吞吐: %.1f KB/秒  (%.2f MB/秒)' % (b/(ms/1000)/1024, b/(ms/1000)/1024/1024))
else:
    print('  补发吞吐: 耗时低于计时精度')
"
        fi
    fi

    sleep 2
done

# ---------- 完整性检查 ----------
echo ""
echo "======== 完整性检查（合并所有 receiver 日志）========"
cat /tmp/recv_*.log > /tmp/all_recv.log 2>/dev/null
TOTAL_RECV=$(wc -l < /tmp/all_recv.log)
TOTAL_DEV=$(tail -1 data.txt | cut -d, -f1)
echo "  接收总数: ${TOTAL_RECV} 行"
echo "  设备产出: ${TOTAL_DEV} 行"
echo "  差异: $((TOTAL_DEV - TOTAL_RECV)) 行（启动跳过 + 每轮在途丢失）"

echo "  --- 重复检查 ---"
DUP=$(cut -d, -f1 /tmp/all_recv.log | sort -n | uniq -d)
if [ -z "$DUP" ]; then echo "  无重复 ✓"; else echo "$DUP" | head -10; fi

echo "  --- 缺口检查 ---"
cut -d, -f1 /tmp/all_recv.log | sort -n | \
  awk 'NR>1 && $1!=p+1 {print "  缺口: " p " -> " $1 " (少 " $1-p-1 " 行)"} {p=$1}' | head -10

# ---------- 收尾 ----------
echo ""
pkill -x collector   2>/dev/null || true
pkill -x receiver    2>/dev/null || true
pkill -x fake_device 2>/dev/null || true
echo "======== 完成 ========"
