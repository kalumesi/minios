//
// minios —— MiniOS 小组项目的用户态命令。
//
//   minios         读取内核运行状态（sys_sysinfo）
//   minios stat    打印系统调用计数表（sys_kstat）
//   minios test    正常用例 + 异常用例的自检
//
// 这个程序的每一条输出都来自内核：它不读 /proc、不做估算，
// 而是通过系统调用让内核把 proc[]、kmem.freelist、ticks 的真实内容交出来。
//
#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/syscall.h"
#include "kernel/sysinfo.h"
#include "user/user.h"

// 系统调用号 -> 名字，用于把计数表打印成人能读的样子。
static char *sysnames[NSYSCALL] = {
  [1] = "fork",     [2] = "exit",     [3] = "wait",     [4] = "pipe",
  [5] = "read",     [6] = "kill",     [7] = "exec",     [8] = "fstat",
  [9] = "chdir",    [10] = "dup",     [11] = "getpid",  [12] = "sbrk",
  [13] = "pause",   [14] = "uptime",  [15] = "open",    [16] = "write",
  [17] = "mknod",   [18] = "unlink",  [19] = "link",    [20] = "mkdir",
  [21] = "close",   [22] = "sync",    [23] = "sysinfo", [24] = "kstat",
};

static void
usage(void)
{
  fprintf(2, "usage: minios [info|stat|test]\n");
  exit(1);
}

// 打印内核运行状态。
static int
cmd_info(void)
{
  struct sysinfo st;
  int r;

  r = sysinfo(&st);
  if (r < 0) {
    fprintf(2, "minios: sysinfo() returned %d\n", r);
    return 1;
  }

  printf("MiniOS kernel state\n");
  printf("  free memory  : %ld bytes\n", st.freemem);
  printf("  free pages   : %ld\n", st.freepages);
  printf("  active procs : %ld\n", st.nproc);
  printf("  uptime       : %ld ticks\n", st.ticks);
  return 0;
}

// 打印系统调用计数表。
static int
cmd_stat(void)
{
  uint64 counts[NSYSCALL];
  uint64 total = 0;
  int i, r;

  r = kstat(counts, NSYSCALL);
  if (r < 0) {
    fprintf(2, "minios: kstat() returned %d\n", r);
    return 1;
  }

  printf("syscall counters (this process is pid %d)\n", getpid());
  for (i = 1; i < r; i++) {
    if (counts[i] == 0)
      continue;
    printf("  %d\t%s\t%ld\n", i,
           sysnames[i] ? sysnames[i] : "(unknown)", counts[i]);
    total += counts[i];
  }
  printf("  total: %ld calls\n", total);
  return 0;
}

static int failures;
static int cases;

static void
check(const char *what, int got, int want)
{
  cases++;
  if (got == want) {
    printf("[PASS] %s  (ret=%d)\n", what, got);
  } else {
    printf("[FAIL] %s  (ret=%d, want %d)\n", what, got, want);
    failures++;
  }
}

static void
check_true(const char *what, int cond)
{
  cases++;
  if (cond) {
    printf("[PASS] %s\n", what);
  } else {
    printf("[FAIL] %s\n", what);
    failures++;
  }
}

// 自检：正常用例确认功能可用，异常用例确认内核不会被用户态写坏，
// 跨页用例确认 copyout 真的逐页查了页表。
static int
cmd_test(void)
{
  struct sysinfo st, st2;
  struct sysinfo *straddle;
  uint64 counts[NSYSCALL];
  uint64 before, pg;
  char *base;

  printf("-- minios selftest --\n");

  // 1. 正常路径：内核把真实状态写进用户态结构体
  check("sysinfo(&st)", sysinfo(&st), 0);
  check_true("sysinfo 读到了非零的空闲内存和进程数",
             st.freemem > 0 && st.freepages > 0 && st.nproc >= 1);
  check("kstat(counts, NSYSCALL)", kstat(counts, NSYSCALL), NSYSCALL);

  // 2. 边界：长度刚好等于已用的最大系统调用号，应该部分拷贝成功
  check("kstat(counts, SYS_kstat)", kstat(counts, SYS_kstat), SYS_kstat);

  // 3. 跨页：把结构体摆在页边界上，逼 copyout 分两页写
  base = sbrk(8192);
  if (base == (char *)-1) {
    check_true("sbrk(8192) 申请两页", 0);
  } else {
    pg = (((uint64)base) & ~(uint64)4095) + 4096;
    straddle = (struct sysinfo *)(pg - sizeof(struct sysinfo) / 2);
    check("sysinfo(跨页地址)", sysinfo(straddle), 0);
  }

  // 4. 异常路径：非法参数必须返回 -1，而不是崩溃、也不能写坏内核
  check("sysinfo(NULL)", sysinfo((struct sysinfo *)0), -1);
  check("sysinfo(0xffffffff)", sysinfo((struct sysinfo *)0xffffffff), -1);
  check("kstat(counts, 0)", kstat(counts, 0), -1);
  check("kstat(counts, -1)", kstat(counts, -1), -1);
  check("kstat(counts, NSYSCALL+1)", kstat(counts, NSYSCALL + 1), -1);
  check("kstat(NULL, 4)", kstat((uint64 *)0, 4), -1);

  // 5. 计数确实在内核里自增：kstat 调一次，它自己的计数就 +1
  kstat(counts, NSYSCALL);
  before = counts[SYS_kstat];
  kstat(counts, NSYSCALL);
  check_true("kstat 的计数随每次调用自增 1",
             counts[SYS_kstat] == before + 1);

  // 6. 单调性：ticks 不会倒退
  sysinfo(&st);
  sysinfo(&st2);
  check_true("ticks 单调不减", st2.ticks >= st.ticks);

  printf("%d cases, %d failed\n", cases, failures);
  printf("MINIOS TEST: %s\n", failures == 0 ? "PASS" : "FAIL");
  return failures == 0 ? 0 : 1;
}

int
main(int argc, char *argv[])
{
  if (argc < 2 || strcmp(argv[1], "info") == 0)
    return cmd_info();
  if (strcmp(argv[1], "stat") == 0)
    return cmd_stat();
  if (strcmp(argv[1], "test") == 0)
    return cmd_test();
  usage();
  return 1;
}
