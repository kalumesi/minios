# MiniOS —— 基于 xv6-riscv 的定制操作系统

课程大作业。统一基线为 MIT 的 **xv6-riscv**，运行在 **QEMU** 上，要求做出一个
「可启动、可解释、可测试」的定制系统，核心闭环是：

> 用户命令 → 进入系统调用 → 访问真实内核数据 → 返回可验证结果

本仓库实现了一条完整、最小、可当场复现的闭环：一个用户命令 `minios`，
通过两个新增的系统调用访问内核里的进程表、空闲页链表和时钟计数，把结果带回用户态，
并附带一套正常 + 异常的自检用例。

---

## 1. 做了什么

| 内容 | 说明 |
| --- | --- |
| 新增系统调用 `SYS_sysinfo`（23） | 读取内核运行状态：空闲内存、空闲页数、活跃进程数、ticks |
| 新增系统调用 `SYS_kstat`（24） | 读取系统调用计数表（每个系统调用被调用了多少次） |
| 新增用户命令 `minios` | `minios` / `minios stat` / `minios test` |
| 内核改动点 | `syscall()` 分发处做原子计数，`kalloc.c`、`proc.c` 各暴露一个只读统计函数 |

设计上刻意选了**只读型**系统调用：全程不改变任何内核状态，因此不会引入并发竞态，
也不会影响 xv6 原有的任何测试用例。这不是"功能缩水"，而是把风险压到最低之后，
把力气花在"讲得清楚"上。

---

## 2. 环境依赖

在 Linux（Ubuntu 22.04 / 24.04）或 WSL2 的 Ubuntu 上验证通过。

```bash
sudo apt update
sudo apt install -y build-essential git gcc-riscv64-linux-gnu qemu-system-misc
```

验证安装：

```bash
riscv64-linux-gnu-gcc --version   # 需要能输出版本号
qemu-system-riscv64 --version
```

本仓库实际验证过的版本：

| 组件 | 版本 |
| --- | --- |
| 系统 | Ubuntu 24.04.5 LTS (WSL2) |
| 交叉编译器 | riscv64-linux-gnu-gcc 13.3.0 |
| QEMU | 8.2.2 |
| 基线 | mit-pdos/xv6-riscv `fa2ddcb7ca87a77af579380a6eafd5aff163b44f` |

---

## 3. 构建与运行

```bash
make            # 编译内核 -> kernel/kernel
make qemu       # 编译并启动 QEMU（会顺带生成 fs.img）
```

进入 QEMU 后会看到 `$` 提示符，直接输入命令：

```text
$ minios
$ minios stat
$ minios test
```

退出 QEMU：按 `Ctrl-A` 松开再按 `X`。

---

## 4. 系统调用语义

### 4.1 `sysinfo(struct sysinfo *st)` — 系统调用号 23

| 项 | 内容 |
| --- | --- |
| 参数 | `st`：用户态 `struct sysinfo` 的地址 |
| 返回 | `0` 成功；`-1` 表示地址非法（`copyout` 失败） |
| 内核动作 | 遍历 `kmem.freelist` 数空闲页 → 遍历 `proc[]` 数活跃进程 → 加锁读 `ticks` |

```c
struct sysinfo {
  uint64 freemem;    // 空闲物理内存字节数
  uint64 freepages;  // 空闲物理页数量
  uint64 nproc;      // 当前活跃（非 UNUSED）的进程数
  uint64 ticks;      // 系统启动以来经过的时钟滴答数
};
```

### 4.2 `kstat(uint64 *buf, int n)` — 系统调用号 24

| 项 | 内容 |
| --- | --- |
| 参数 | `buf`：用户态 `uint64` 数组地址；`n`：数组长度（元素个数） |
| 返回 | 实际复制的元素个数 `n`；`n <= 0` 或 `n > NSYSCALL` 或地址非法时返回 `-1` |
| 内核动作 | 把 `syscall_counts[]` 整表 `copyout` 到用户态 |

计数在内核 `syscall()` 分发处完成：

```c
if (num > 0 && num < NELEM(syscalls) && syscalls[num]) {
  // 先计数，再分发。用原子自增，多核同时调用也不会丢计数。
  __sync_fetch_and_add(&syscall_counts[num], 1);
  p->trapframe->a0 = syscalls[num]();
}
```

---

## 5. 代码改动清单

| 文件 | 改动 |
| --- | --- |
| `kernel/sysinfo.h` | **新增**。内核与用户态共享的 `struct sysinfo` 与 `NSYSCALL` |
| `kernel/syscall.h` | 新增 `SYS_sysinfo 23`、`SYS_kstat 24` |
| `kernel/syscall.c` | 声明两个处理函数、往 `syscalls[]` 加表项、在 `syscall()` 里做原子计数 |
| `kernel/sysproc.c` | **新增** `sys_sysinfo()`、`sys_kstat()` |
| `kernel/kalloc.c` | **新增** `kfreepages()`：加锁遍历 `kmem.freelist` |
| `kernel/proc.c` | **新增** `nproc()`：逐个进程加锁统计非 `UNUSED` 的进程数 |
| `kernel/defs.h` | 补 `kfreepages()`、`nproc()`、`syscall_counts[]` 的声明 |
| `user/user.h` | 增加 `sysinfo()`、`kstat()` 原型 |
| `user/usys.pl` | 增加两条 `entry("sysinfo")` / `entry("kstat")`，由它生成汇编桩 |
| `user/minios.c` | **新增**。用户命令，支持 `info` / `stat` / `test` |
| `Makefile` | `UPROGS` 里加 `$U/_minios`，让它被编进文件系统镜像 |

除以上 11 个文件外，内核其余部分与上游基线**完全一致**。

---

## 6. 一条命令的完整链路

以 `minios stat` 为例：

```text
shell 解析出命令
  └─ exec 加载 user/_minios
       └─ minios.c: kstat(counts, 32)
            └─ user/usys.S:  li a7, SYS_kstat ; ecall      ← 用户态到此为止
                 └─ kernel/trap.c: usertrap() 判定为系统调用
                      └─ kernel/syscall.c: syscall() 查 syscalls[] 表
                           ├─ __sync_fetch_and_add(&syscall_counts[24], 1)
                           └─ kernel/sysproc.c: sys_kstat()
                                ├─ 校验 n（1..NSYSCALL）
                                └─ copyout() 把 syscall_counts[] 写回用户地址空间
                                     └─ 返回 32
       └─ minios.c: 按号打印计数表
```

想现场证明"真的进了内核"，两种办法：

1. 在 `kernel/sysproc.c` 的 `sys_sysinfo()` 第一行加 `printk("sys_sysinfo called\n");`
   重新 `make qemu`，命令一执行内核就打印一行 —— 用户态是打不出这行的。
2. `make qemu-gdb` 另开一个终端 `riscv64-linux-gnu-gdb kernel/kernel`，
   在 `sys_sysinfo` 上下断点，命令执行时会停在内核里。

---

## 7. 测试

### 7.1 一键验收

```bash
make test                    # 等价于 sh tests/run_tests.sh
```

脚本会编译、启动 QEMU、依次执行三条命令、把完整输出存到 `/tmp/minios-demo.txt`，
并检查是否出现 `MINIOS TEST: PASS`。

想刷新仓库里那份运行记录时，显式指定输出路径：

```bash
LOG=docs/demo-output.txt make test
```

### 7.2 手动验收

```bash
make qemu
```

```text
$ minios test
-- minios selftest --
[PASS] sysinfo(&st)  (ret=0)
[PASS] sysinfo 读到了非零的空闲内存和进程数
[PASS] kstat(counts, NSYSCALL)  (ret=32)
[PASS] kstat(counts, SYS_kstat)  (ret=24)
[PASS] sysinfo(跨页地址)  (ret=0)
[PASS] sysinfo(NULL)  (ret=-1)
[PASS] sysinfo(0xffffffff)  (ret=-1)
[PASS] kstat(counts, 0)  (ret=-1)
[PASS] kstat(counts, -1)  (ret=-1)
[PASS] kstat(counts, NSYSCALL+1)  (ret=-1)
[PASS] kstat(NULL, 4)  (ret=-1)
[PASS] kstat 的计数随每次调用自增 1
[PASS] ticks 单调不减
13 cases, 0 failed
MINIOS TEST: PASS
```

### 7.3 用例设计

| 类型 | 用例 | 期望 |
| --- | --- | --- |
| 正常 | `sysinfo(&st)` | 返回 0，且空闲内存、进程数非零 |
| 正常 | `kstat(counts, NSYSCALL)` | 返回 32 |
| 正常 | 连续两次 `kstat` | `kstat` 自身计数 +1，证明计数在内核里真实自增 |
| 正常 | 连续两次 `sysinfo` | `ticks` 单调不减 |
| 边界 | `kstat(counts, SYS_kstat)` | 返回 24，按请求长度部分拷贝 |
| 边界 | `kstat(counts, 0)` | -1 |
| 边界 | `kstat(counts, -1)` | -1（负数长度） |
| 边界 | `kstat(counts, NSYSCALL+1)` | -1（超过表长） |
| 跨页 | `sysinfo(跨页地址)` | 返回 0，结构体横跨页边界，`copyout` 必须逐页写入 |
| 异常 | `sysinfo(NULL)` | -1，不崩 |
| 异常 | `sysinfo(0xffffffff)` | -1，不崩 |
| 异常 | `kstat(NULL, 4)` | -1 |

异常用例的意义在于：非法指针必须被 `copyout` 拦下来，内核不能因为用户传了个坏地址就崩。
跨页用例的意义在于：`copyout` 是逐页 `walkaddr` 的，只有真的跨页写成功，才说明这条路径没写错。

---

## 8. 目录结构

```text
.
├── kernel/             # 内核（含本次改动的 8 个文件）
│   └── sysinfo.h       # 新增：内核与用户态共享结构
├── user/               # 用户程序
│   └── minios.c        # 新增：本项目的命令
├── tests/
│   └── run_tests.sh    # 一键验收
├── docs/
│   ├── demo-guide.md   # 现场演示手册（五步台词 + 现场小改方案）
│   └── demo-output.txt # 一次真实验收的完整输出
├── Makefile
└── README.md
```

---

## 9. 仓库地址

```text
https://github.com/kalumesi/minios
```

```bash
git clone git@github.com:kalumesi/minios.git
```

---

## 10. 已知边界

- 两个系统调用都是**只读**的，不改变内核状态，因此不需要额外的事务或回滚。
- `syscall_counts` 只统计"分发成功"的调用；未知系统调用号不会进表。
- `kstat` 一次最多取 `NSYSCALL`（32）项，够覆盖当前全部系统调用；以后加新调用要同步改这个宏。
- 用户态打印的是**调用瞬间**的快照，不保证跨命令之间连续。

---

## 11. 项目分工

单人项目：环境搭建、内核改动、用户命令、测试脚本、文档均由本人独立完成。
