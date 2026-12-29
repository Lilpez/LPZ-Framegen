// SPDX-License-Identifier: GPL-3.0-or-later
/* boot3 against a simulated game memory. cd here; clang -w -Imock -DLPZ_GAME=1003 -DFOUR_BUF -DLPZ_LATENCY_TEST -o /tmp/t boot3_host.c boot3_host_stubs.c -lm && /tmp/t */
#define _GNU_SOURCE
#include <sys/types.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/mman.h>
#define CTL_KERN 0
#define KERN_PROC 0
#define KERN_PROC_PROC 0
#define KERN_PROC_PID 0
#include <sys/user.h>
static int g_proc;   /* 1 = one eboot.bin runs, pid 5 */
static int sysctl(int*m,int n,void*o,size_t*s,void*a,size_t b){ if(!g_proc||m[3]) return 0;
  struct kinfo_proc k; memset(&k,0,sizeof k); k.ki_structsize=sizeof k; k.ki_pid=5; strcpy(k.ki_comm,"eboot.bin"); if(o) memcpy(o,&k,sizeof k); *s=sizeof k; return 0; }
static int sysctlbyname(const char*n,void*o,size_t*s,void*a,size_t b){ return -1; }
unsigned kernel_get_fw_version(void){ return 0x13600000; }
#define main boot3_main
#include "../../boot3/main.c"
#undef main
#undef kernel_proc_copyin
#undef kernel_proc_copyout
static uint8_t *M; static int nw;   /* fake game memory, addresses 0..0xf000000 */
int kernel_proc_copyin(pid_t p,const void*b,intptr_t a,size_t n){ if(a<0||a+n>0xf000000) return -1; memcpy(M+a,b,n); nw++; return 0; }
int kernel_proc_copyout(pid_t p,intptr_t a,void*b,size_t n){ if(a<0||a+n>0xf000000) return -1; memcpy(b,M+a,n); return 0; }
int kernel_get_vmem_protection(pid_t p,intptr_t a,size_t n){ return 7; } int kernel_mprotect(pid_t p,intptr_t a,size_t n,int r){ return 0; }
#define EHF 0xa000000
intptr_t kernel_get_proc(pid_t p){ return 0x1000; }
int kernel_copyout(intptr_t a,void*b,size_t n){ if(n==8){ *(uint64_t*)b=0x2000; return 0; } struct eh_obj o; memset(&o,0,sizeof o); o.mapbase=0x400000; o.mapsize=0xe800000; o.eh_frame=EHF; o.eh_frame_size=0x100000; memcpy(b,&o,n); return 0; }
static int g_lib; int kernel_dynlib_handle(pid_t p,const char*s,uint32_t*h){ return g_lib&&!strcmp(s,"libkernel.sprx")?0:-1; }
intptr_t kernel_dynlib_dlsym(pid_t p,uint32_t h,const char*s){ return !strcmp(s,"sceKernelAllocateDirectMemory")?0x800001110:!strcmp(s,"sceKernelGetDirectMemorySize")?0x800002220:!strcmp(s,"sceKernelMapDirectMemory")?0x800003330:!strcmp(s,"mmap")?0x800004440:0; }
#define kill(p,s) 0
/* as seen on a console (fw 9.00): the ID starts 4 bytes before the member title_id, which only holds the digits */
static const char *g_title; int sceKernelGetAppInfo(pid_t p, app_info_t*i){ if(!g_title) return -1; memset(i,0,sizeof *i); memcpy(i->title_id-4,g_title,strlen(g_title)+1); return 0; } int sceRegMgrGetInt(uint32_t k,int*v){ return -1; }
int sceNotificationSend(int a,bool b,const char*c){ return 0; }
#define W(rva,p,n) memcpy(M+BASE+(rva),p,n)
static void grp(const struct fix_site*s,int n){ for(int i=0;i<n;i++) W(s[i].rva,s[i].orig,s[i].len); }
static void fresh(void){ memset(M,0,0xf000000); nw=0; uint8_t orig[5]=GB_REG_ORIG;
  W(GB_HEAP_IMM,STOCK,10); for(int i=0;i<10;i++) W(POOL_RVAS[i],&POOL_STOCK,8); W(GB_REG_HOOK,orig,5);
  W(GB_RATE_SITE,RATE_GAME,7);
  uint32_t st[4]={GB_STUB_REG2,GB_STUB_ALLOC,GB_STUB_DMSIZE,GB_STUB_MAP}; for(int i=0;i<4;i++){ uint8_t c[6]={0xff,0x25}; int32_t d=gb_stub_slot(st[i])-(st[i]+6); memcpy(c+2,&d,4); W(st[i],c,6); }
  grp(WEATHER_FIX,7); grp(MB_FIX,2); grp(GFX_FIX,3); grp(DARK_EDGES_FIX,5); grp(REFL_FIX,1); grp(BVH_FIX,1); grp(SOFTSH_FIX,1); grp(RTSH_FIX,2); grp(&g_lod_fix,1); grp(PRO_FIX,1);
  uint8_t r[18]={0xc4,0xe2,0x79,0x18,5,0,0,0,0,0xc5,0xf8,0x13,0x87,0x90,0,0,0,0xc3}; int32_t d=0x9900000-(GB_RES_FN+9); memcpy(r+5,&d,4); float f=2.f/3; W(GB_RES_FN,r,18); W(0x9900000,&f,4); }
#define CK(x) do{ int k_=!!(x); printf("%s %s\n",k_?"ok  ":"FAIL",#x); fail+=!k_;}while(0)
int main(void){ int fail=0; g_log=stdout;
  g_proc=1; g_title="PPSA01547"; CK(find_game()==5); g_title="PPSA38500"; CK(find_game()==5); g_title="PPSA29660"; CK(find_game()==5); g_title="PPSA01548"; CK(find_game()<0); g_title="CUSA01547"; CK(find_game()<0); g_proc=0; g_title=0;
  M=mmap(0,0xf000000,3,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); vi_cfg_load();
  fresh(); CK(try_patch(5)==1); CK(M[CAVE_HOOK]==0xe8); int32_t r; memcpy(&r,M+CAVE_HOOK+1,4); CK(CAVE_HOOK+5+r==(int64_t)g_cave_va); CK(!memcmp(M+g_cave_va,CAVE_CODE,sizeof CAVE_CODE));
#if GB_IMPORTS_BY_NAME
  CK(M[CAVE_STATE]==CAVE_HOLD); CK(imports_by_name(5)==0 && M[CAVE_STATE]==CAVE_HOLD); g_lib=1; CK(imports_by_name(5)==1 && M[CAVE_STATE]==0);
  { int d=0; for(size_t i=0;i<sizeof CAVE_CODE;i++) d+=M[g_cave_va+i]!=CAVE_CODE[i]; CK(d>0&&d<=32);
    uint64_t want[4]={0x800001110,0x800002220,0x800003330,0x800004440}, old[4]={BASE+GB_STUB_ALLOC,BASE+GB_STUB_DMSIZE,BASE+GB_STUB_MAP,CAVE_MMAP};
    for(int k=0;k<4;k++) CK(memmem(M+g_cave_va,sizeof CAVE_CODE,&want[k],8) && !memmem(M+g_cave_va,sizeof CAVE_CODE,&old[k],8)); }
  CK(imports_by_name(5)<0);
#else
  CK(M[CAVE_STATE]==0);
#endif
 
  apply_fix_group(5,WEATHER_FIX,7,"w"); apply_fix_group(5,MB_FIX,2,"mb"); apply_fix_group(5,GFX_FIX,3,"g"); res_learn(5); build_res_fix(60); apply_fix_group(5,&g_res_fix,1,"res"); CK(M[BASE+GB_RES_FN]==0xb8); gfx_extra_apply(5);
  CK(M[BASE+BVH_FIX[0].rva]==0x31);
  { int32_t a,b; memcpy(&a,g_lod_fix.orig+12,4); memcpy(&b,g_lod_fix.patch+11,4); CK(g_lod_fix.rva+16+a==g_lod_fix.rva+15+b); CK(LPZ_GAME!=1003||g_lod_fix.rva+16+a==0xd6b2348); }
  for(int i=0;i<5;i++){ const struct fix_site*s=&DARK_EDGES_FIX[i]; int32_t o,p; memcpy(&o,s->orig+4,4); memcpy(&p,s->patch+4,4); printf("dark %d reads %#x -> %#x\n",i,s->rva+s->len+o,s->rva+s->len+p); }
  fresh(); M[BASE+(GB_IMPORTS_BY_NAME?GB_STUB_REG2:GB_STUB_MAP)+2]^=1; nw=0; CK(try_patch(5)==-5 && nw==0);
  fresh(); M[CAVE_HOOK+2]^=1; nw=0; CK(try_patch(5)==-5 && nw==0);
  fresh(); memset(M+BASE+(GB_IMPORTS_BY_NAME?GB_STUB_REG2:GB_STUB_ALLOC),0,6); nw=0; CK(try_patch(5)==0 && nw==0 && !strcmp(g_wait,GB_IMPORTS_BY_NAME?"RegisterBuffers2":"AllocateDirectMemory"));
  fresh(); memset(M+BASE+GB_HEAP_IMM,0,10); nw=0; CK(try_patch(5)==0 && nw==0 && !strcmp(g_wait,"game code empty"));
  fresh(); M[BASE+GB_HEAP_IMM]=1; nw=0; CK(try_patch(5)==-9 && nw==0);
  fresh(); M[CAVE_STATE+8]=1; nw=0; CK(try_patch(5)==-8 && nw==0);
  /* next to Leonida: its rule for "another mod sets the frame rate" (cave_guard.h, code_foreign): a byte that is neither the game's nor its own, and not 0 */
  { static const uint8_t F60[7]={0xb8,0x3c,0,0,0,0x66,0x90}, F40[7]={0xb8,0x28,0,0,0,0x66,0x90}; const uint8_t*s=M+BASE+GB_RATE_SITE; int f60=0,f40=0;
    fresh(); g_claim=0; leonida_claim_rate(5); CK(g_claim==RATE_CLAIMED && nw==1); for(int k=0;k<7;k++){ f60|=s[k]&&s[k]!=RATE_GAME[k]&&s[k]!=F60[k]; f40|=s[k]&&s[k]!=RATE_GAME[k]&&s[k]!=F40[k]; } CK(f60&&f40);
    CK(!memcmp(s+1,RATE_GAME+1,6)); fresh(); g_claim=0; W(GB_RATE_SITE,F60,7); leonida_claim_rate(5); CK(g_claim==RATE_FOREIGN && nw==0 && !memcmp(s,F60,7));
    fresh(); g_claim=0; memset(M+BASE+GB_RATE_SITE,0,7); leonida_claim_rate(5); CK(g_claim==RATE_NOT_LOADED && nw==0); }
  fresh(); { uint8_t z=0; W(0x9900000,&z,1); } memset(g_res_fix.orig+5,0,4); res_learn(5); apply_fix_group(5,&g_res_fix,1,"res-wrong-constant"); CK(M[BASE+GB_RES_FN]==0xc4);
  printf(fail?"FAILED %d\n":"ALL OK\n",fail); return fail; }
