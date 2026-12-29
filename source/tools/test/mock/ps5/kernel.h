#pragma once
#include <sys/types.h>
#include <stdint.h>
int kernel_proc_copyin(pid_t,const void*,intptr_t,size_t); int kernel_proc_copyout(pid_t,intptr_t,void*,size_t);
int kernel_get_vmem_protection(pid_t,intptr_t,size_t); int kernel_mprotect(pid_t,intptr_t,size_t,int);
intptr_t kernel_get_proc(pid_t); int kernel_copyout(intptr_t,void*,size_t); int kernel_dynlib_handle(pid_t,const char*,uint32_t*); intptr_t kernel_dynlib_dlsym(pid_t,uint32_t,const char*);
uint32_t kernel_get_fw_version(void);
