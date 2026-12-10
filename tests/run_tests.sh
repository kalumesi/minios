#!/bin/sh
#
# MiniOS 一键验收脚本
#
#   编译内核与用户程序 -> 启动 QEMU -> 依次执行 minios / minios stat / minios test
#   -> 把完整输出存到 $LOG（默认 /tmp/minios-demo.txt）-> 检查是否出现 "MINIOS TEST: PASS"
#
# 用法：sh tests/run_tests.sh        （或在仓库根目录 make test）
#   想刷新仓库里那份运行记录：LOG=docs/demo-output.txt sh tests/run_tests.sh
# 依赖：gcc-riscv64-linux-gnu、qemu-system-riscv64、make
#
set -u

cd "$(dirname "$0")/.." || exit 1

LOG=${LOG:-/tmp/minios-demo.txt}
mkdir -p "$(dirname "$LOG")"

if ! command -v qemu-system-riscv64 >/dev/null 2>&1; then
  echo "缺少 qemu-system-riscv64，请先执行："
  echo "  sudo apt install -y gcc-riscv64-linux-gnu qemu-system-misc"
  exit 1
fi

echo "[1/3] 编译内核与用户程序 ..."
make -s -j4 || exit 1
make -s -j4 fs.img || exit 1

echo "[2/3] 启动 QEMU 并执行 minios（约 15 秒）..."
{
  sleep 5
  printf 'minios\n';      sleep 2
  printf 'minios stat\n'; sleep 2
  printf 'minios test\n'; sleep 3
} | timeout 45 qemu-system-riscv64 \
      -machine virt -bios none -kernel kernel/kernel \
      -m 128M -smp 3 -nographic \
      -global virtio-mmio.force-legacy=false \
      -drive file=fs.img,if=none,format=raw,id=x0 \
      -device virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0 \
      >"$LOG" 2>&1

echo "[3/3] 校验输出 ..."
if grep -q 'MINIOS TEST: PASS' "$LOG"; then
  echo "PASS  全部用例通过，完整输出见 $LOG"
  grep -E '^\[(PASS|FAIL)\]|^MINIOS TEST|cases, ' "$LOG"
  exit 0
fi

echo "FAIL  输出里没有 'MINIOS TEST: PASS'，最后 30 行如下："
tail -30 "$LOG"
exit 1
