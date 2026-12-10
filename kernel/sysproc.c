#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"
#include "vm.h"
#include "sysinfo.h"

uint64
sys_exit(void)
{
  int n;
  argint(0, &n);
  kexit(n);
  return 0; // not reached
}

uint64
sys_getpid(void)
{
  return myproc()->pid;
}

uint64
sys_fork(void)
{
  return kfork();
}

uint64
sys_wait(void)
{
  uint64 p;
  argaddr(0, &p);
  return kwait(p);
}

uint64
sys_sbrk(void)
{
  uint64 addr;
  int t;
  int n;

  argint(0, &n);
  argint(1, &t);
  addr = myproc()->sz;

  if (t == SBRK_EAGER || n < 0) {
    if (growproc(n) < 0) {
      return -1;
    }
  } else {
    // Lazily allocate memory for this process: increase its memory
    // size but don't allocate memory. If the processes uses the
    // memory, vmfault() will allocate it.
    if (addr + n < addr)
      return -1;
    if (addr + n > TRAPFRAME)
      return -1;
    myproc()->sz += n;
  }
  return addr;
}

uint64
sys_pause(void)
{
  int n;
  uint ticks0;

  argint(0, &n);
  if (n < 0)
    n = 0;
  acquire(&tickslock);
  ticks0 = ticks;
  while (ticks - ticks0 < n) {
    if (killed(myproc())) {
      release(&tickslock);
      return -1;
    }
    sleep_prepare(&ticks);
    release(&tickslock);
    sleep();
    acquire(&tickslock);
  }
  release(&tickslock);
  return 0;
}

uint64
sys_kill(void)
{
  int pid;

  argint(0, &pid);
  return kkill(pid);
}

// return how many clock tick interrupts have occurred
// since start.
uint64
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

// MiniOS：把内核当前运行状态打包返回给用户态。
// 参数：addr —— 用户态 struct sysinfo 的地址。
// 返回：0 成功；-1 表示地址非法（copyout 失败）。
uint64
sys_sysinfo(void)
{
  uint64 addr;
  struct sysinfo st;

  argaddr(0, &addr);

  st.freepages = kfreepages();
  st.freemem = st.freepages * PGSIZE;
  st.nproc = nproc();

  acquire(&tickslock);
  st.ticks = ticks;
  release(&tickslock);

  if (copyout(myproc()->pagetable, myproc()->sz, addr, (char *)&st,
              sizeof(st)) < 0)
    return -1;
  return 0;
}

// MiniOS：把系统调用计数表复制到用户态。
// 参数：addr —— 用户态 uint64 数组地址；n —— 数组长度（元素个数）。
// 返回：实际复制的元素个数；参数非法时返回 -1。
uint64
sys_kstat(void)
{
  uint64 addr;
  int n;

  argaddr(0, &addr);
  argint(1, &n);

  if (n <= 0 || n > NSYSCALL)
    return -1;
  if (copyout(myproc()->pagetable, myproc()->sz, addr,
              (char *)syscall_counts, (uint64)n * sizeof(uint64)) < 0)
    return -1;
  return n;
}
