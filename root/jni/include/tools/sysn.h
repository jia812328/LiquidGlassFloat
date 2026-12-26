#pragma once
#include <stdio.h>              // printf, fopen, fgets, sprintf
#include <unistd.h>             // ssize_t,size_t
#include <stdint.h>//uintptr_t,无符号的
#include <dirent.h>             // opendir, readdir (用于遍历 /proc)
#include <sys/syscall.h>        // syscall 函数 (用于调用系统调用)
#include <stdlib.h>
#include <string.h>
struct iovec{
    void*iov_base;
    size_t iov_len;

};
int pid = -1;
int getPID(const char *packageName) {
    DIR *dir = opendir("/proc");
    if (!dir) return -1;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        int id = atoi(entry->d_name);
        if (id != 0) {
            char path[64];
            sprintf(path, "/proc/%d/cmdline", id);
            FILE *fp = fopen(path, "r");
            if (fp) {
                char cmdline[256];
                fgets(cmdline, sizeof(cmdline), fp);
                fclose(fp);
                // 去掉末尾换行符
                cmdline[strcspn(cmdline, "\n")] = '\0';
                if (strcmp(packageName, cmdline) == 0) {
                    closedir(dir);
                    return id;
                }
            }
        }
    }
    closedir(dir);
    return -1;
}

long getBss(int pid1,const char *name)
{
	FILE *fp;
	int cnt = 0;
	long start = 0;
	char tmp[256];
	char line[1024];
	char fname[128];
	sprintf(fname, "/proc/%d/maps", pid1);
	fp = fopen(fname, "r");
	if (!fp) {
		return 0; // 或者打印错误日志
	}
	while (fgets(tmp, sizeof(tmp), fp)) {
		if (cnt == 1) {
			if (strstr(tmp, "[anon:.bss]") != NULL) {
				sscanf(tmp, "%lx-%*lx", &start);
				break;
			} else {
				cnt = 0;
			}
		}
		if (strstr(tmp, name) != NULL) {
			cnt = 1;
		}
	}
	fclose(fp);
	return start;
}


inline bool read_mem(int pid, uintptr_t addr, void *buf, size_t size)
{
    
    struct iovec local[1];
    local[0].iov_base = buf;     
    local[0].iov_len  = size;    

    
    struct iovec remote[1];
    remote[0].iov_base = (void*)addr;  
    remote[0].iov_len  = size;         
 
    ssize_t bytes = syscall(270, pid, local, 1, remote, 1, 0);    
    return (bytes == (ssize_t)size);
}

inline uintptr_t getZZ(uintptr_t addr)
{
    uintptr_t var = 0;
    read_mem(pid, addr, &var, sizeof(var));  
    return var;
}

inline int get_Int(unsigned long addr)
{
	int var = 0;
	read_mem(pid, addr, &var, sizeof(var));
	return (var);
}
inline float get_Float(unsigned long addr)
{
	float var = 0;
	read_mem(pid, addr, &var, sizeof(var));
	return (var);
}

inline bool write_mem(int pid, uintptr_t addr, void *buf, size_t size)
{
    struct iovec local[1];
    local[0].iov_base = buf;
    local[0].iov_len  = size;    

    struct iovec remote[1];
    remote[0].iov_base = (void*)addr;
    remote[0].iov_len  = size;         


    ssize_t bytes = syscall(271, pid, local, 1, remote, 1, 0);

    return (bytes == (ssize_t)size);
}


inline void writedata(int pid, uintptr_t addr, int val)
{
    write_mem(pid, addr, &val, sizeof(val));
}

