// MiniOS 小组项目：内核与用户态共享的定义。
//
// 注意：本文件刻意不包含 kernel/types.h。
// 使用前请先包含类型头（内核侧包含 "defs.h"，用户侧包含 "kernel/types.h"），
// 这样同一份定义可以被两边复用，而不会重复定义 typedef。

#ifndef MINIOS_SYSINFO_H
#define MINIOS_SYSINFO_H

// 系统调用计数表的长度，必须 >= kernel/syscall.h 中最大的系统调用号 + 1。
#define NSYSCALL 32

// sysinfo() 的返回体。四个字段都不是算出来的常量，
// 而是内核运行时的真实状态，由内核在系统调用里现场读取。
struct sysinfo {
  uint64 freemem;    // 空闲物理内存字节数
  uint64 freepages;  // 空闲物理页数量
  uint64 nproc;      // 当前活跃（非 UNUSED）的进程数
  uint64 ticks;      // 系统启动以来经过的时钟滴答数
};

#endif
