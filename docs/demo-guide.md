# 现场演示手册

验收要求：任何功能都要**能运行、能复现、能解释**，现场完成五件事。
这份手册按五件事逐条给出「敲什么、看什么、说什么」，以及第 5 步被要求现场小改时的三个保险方案。

---

## 上台前 3 分钟

```bash
cd <仓库根目录>
make -s -j4 && make -s -j4 fs.img   # 先编好，避免现场等编译
```

准备两个终端窗口：一个跑 QEMU，一个放着代码（`kernel/sysproc.c`、`kernel/syscall.c`）。
屏幕字号调大，QEMU 里的输出要能让最后一排看清。

---

## 第 1 步 · 启动

**敲：**

```bash
make qemu
```

**看：** 直接落到 `$` 提示符，不需要任何手工挂载。

**说：** 「基线是 xv6-riscv，交叉编译器 riscv64-linux-gnu-gcc 13.3，QEMU 8.2，
一条 `make qemu` 完成编译、生成文件系统镜像、启动三个 hart，然后进 shell。
依赖版本写在 README 第 2 节，换台机器照这个装就能起来。」

---

## 第 2 步 · 运行

**敲：**

```text
$ minios
```

**看：**

```text
MiniOS kernel state
  free memory  : 133246976 bytes
  free pages   : 32531
  active procs : 3
  uptime       : 48 ticks
```

**说：** 「这四个数字没有一个是算出来的常量，全部是内核现场读出来的：
`free pages` 是遍历 `kmem.freelist` 数出来的空页，
`active procs` 是遍历 `proc[]` 数非 `UNUSED` 的进程，
`ticks` 是加 `tickslock` 锁读的时钟计数。」

**再敲：**

```text
$ minios stat
```

**说：** 「这张表是内核里 `syscall_counts[]` 的原样拷贝，每一行是某个系统调用从开机到现在被调用的次数。
注意 `write` 特别多，因为每次 `printf` 都走 `write`。」

---

## 第 3 步 · 进入内核

**展示三处代码（按调用顺序）：**

| 位置 | 说明 |
| --- | --- |
| `user/usys.pl` | 生成汇编桩：把系统调用号塞进 `a7`、参数进 `a0`–`a2`，然后 `ecall` |
| `kernel/syscall.c` | `syscall()` 里 `num = p->trapframe->a7`，查 `syscalls[]` 表分发，并在此处做计数 |
| `kernel/sysproc.c` | `sys_sysinfo()` / `sys_kstat()` 的具体实现 |

**现场证明"真的进了内核"（二选一）：**

方案 A（最快，10 秒）：

```c
// kernel/sysproc.c，sys_sysinfo() 第一行
printk("sys_sysinfo called by pid %d\n", myproc()->pid);
```

重新 `make qemu`，执行 `minios`，屏幕上多出内核打印的那一行 —— 用户态程序是打不出这种格式的。
演示完记得删掉这行。

方案 B（更有说服力）：

```bash
make qemu-gdb          # 一个终端
riscv64-linux-gnu-gdb kernel/kernel   # 另一个终端
(gdb) b sys_sysinfo
(gdb) c
```

执行 `minios`，gdb 会停在内核函数里，此时可以 `bt` 看调用栈从 `syscall` 一路下来。

---

## 第 4 步 · 验证

**敲：**

```text
$ minios test
```

**看：** 13 条用例，`MINIOS TEST: PASS`。

**说（按三段讲）：**

1. **四个正常用例**：`sysinfo` 返回 0 且读到的内存/进程数非零；`kstat` 返回 32；
   连续两次 `kstat` 后它自己的计数正好 +1 —— 这一条证明计数是在内核里真实自增的，不是用户态编的；
   连续两次 `sysinfo` 的 `ticks` 不会倒退。
2. **六个异常与边界用例**：空指针、`0xffffffff` 这种非法高地址、长度 0、长度为负、
   长度超过表长、空缓冲区。全部必须返回 `-1`，内核不能崩。这是因为 `copyout` 会逐页查页表，非法地址直接失败。
3. **一条跨页用例（这条最能讲）**：把 `struct sysinfo` 故意摆在页边界上，让它横跨两页，
   逼 `copyout` 走「拆成两段、逐页 `walkaddr`」的分支。返回 0 才说明这条最容易写错的路径是对的 ——
   如果内核直接用 `memmove` 写用户地址，这条要么崩、要么写坏别的页。

---

## 第 5 步 · 解释 + 现场小改

这一关考的是「你到底懂不懂自己交的东西」。以下三个改法都只动 1–2 行，任选其一即可。

### 改法 A：改"活跃进程"的定义（最推荐，考状态机）

**文件：** `kernel/proc.c` 的 `nproc()` 末尾附近

```c
    if (p->state != UNUSED)      // 改前：非 UNUSED 都算活跃
      n++;
```

```c
    if (p->state == RUNNABLE || p->state == RUNNING)   // 改后：只数"能马上上 CPU 的"
      n++;
```

重新 `make qemu`，跑 `minios`，`active procs` 从 3 变成 **1**。

**别只写 `== RUNNABLE`**：当前正在跑的这个 minios，状态是 `RUNNING` 而不是 `RUNNABLE`，
只判 `RUNNABLE` 会数出 `0`，连 `minios test` 里"读到的进程数非零"那条都会变红。
被问到这点反而是加分项 —— 它说明你分得清 `RUNNABLE` 和 `RUNNING`。

**说：** 「xv6 的进程状态有 UNUSED / USED / SLEEPING / RUNNABLE / RUNNING / ZOMBIE。
刚才 shell 在等我输入，它和 init 都在 SLEEPING；只有当前这个 minios 在跑，状态是 RUNNING。
所以数字从 3 掉到 1。这个字段统计的是我定义的口径，不是写死的。」

### 改法 B：改返回值语义（考"改完要回归"）

**文件：** `kernel/sysproc.c` 的 `sys_sysinfo()`

```c
  return 0;                       // 改前：成功返回 0
```

```c
  return sizeof(st);              // 改后：成功返回写入的字节数
```

重新跑 `minios test`，第一条用例会变成 `[FAIL] sysinfo(&st) (ret=32, want 0)`。

**说：** 「返回值语义一变，用户态的断言就得跟着改，否则测试立刻红。
这正是第 4 步要跑测试的意义 —— 它保证我改完还知道自己在改什么。」
把 `user/minios.c` 里对应断言改成 `sizeof(struct sysinfo)`，测试重新变绿。

### 改法 C：改表长上限（考边界）

**文件：** `kernel/sysinfo.h`

```c
#define NSYSCALL 32     // 改前
```

```c
#define NSYSCALL 40     // 改后（注意别改小：sysnames[] 里写了 [24] = "kstat"）
```

重新跑，`kstat(counts, NSYSCALL)` 那条会从"返回 32"变成"返回 40"，
而 `kstat(counts, NSYSCALL+1)` 仍然正确返回 -1 —— 边界判断跟着宏一起走，没有写死数字。

---

## 常见追问与回答

| 问题 | 回答 |
| --- | --- |
| 为什么不读 `/proc`？ | xv6 没有 procfs，用户态拿内核数据只有系统调用这一条路。 |
| 为什么遍历 freelist 要加锁？ | `kmem.freelist` 三个 hart 都会改，遍历时必须持 `kmem.lock`，否则可能读到正在被摘除的节点。 |
| 为什么遍历 proc 要逐个加锁？ | `p->state` 由 `p->lock` 保护，fork/exit 会改它；不加锁可能读到中间态。 |
| 计数为什么要原子？ | 三个 hart 可能同时进 `syscall()`，普通 `++` 会丢更新，用 `__sync_fetch_and_add`。 |
| 用户态和内核怎么共享结构体？ | `kernel/sysinfo.h` 一份定义两边用，`copyout` 按字节拷，布局一致就不会错。 |
| 如果用户传的地址指向只读代码段？ | xv6 用户页没有写保护，`copyout` 只校验地址是否映射、是否越界，不校验权限。这是 xv6 的已知简化。 |
| 这个功能有什么用？ | 它是"把内核真实状态暴露给用户态"的最小完整例子，监控、诊断类命令都是这个套路。 |

---

## 时间控制

| 步骤 | 建议用时 |
| --- | --- |
| 启动 | 1 分钟 |
| 运行 | 1.5 分钟 |
| 进入内核 | 2 分钟 |
| 验证 | 2 分钟 |
| 解释 + 小改 | 2.5 分钟 |
| 合计 | 约 9 分钟 |
