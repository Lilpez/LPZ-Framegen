#pragma once
struct kinfo_proc { int ki_structsize; int ki_pid; char ki_comm[20]; long ki_flag; char ki_stat; };
