/**
 * @file syscalls.c
 * @brief newlib-nano 最小系统调用桩。
 *
 * 固件没有文件系统或标准输入输出；这些桩只满足链接器和少量 C 库需求。
 * 项目调试信息通过自定义串口协议发送，不使用 printf。
 */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>

extern char _end;
extern char _estack;
static char *heap_end;

int _close(int file)
{
    (void)file;
    errno = EBADF;
    return -1;
}

int _fstat(int file, struct stat *status)
{
    (void)file;
    if (status != NULL) {
        status->st_mode = S_IFCHR;
        return 0;
    }
    errno = EINVAL;
    return -1;
}

int _isatty(int file)
{
    (void)file;
    return 1;
}

int _lseek(int file, int offset, int whence)
{
    (void)file;
    (void)offset;
    (void)whence;
    return 0;
}

int _read(int file, char *buffer, int length)
{
    (void)file;
    (void)buffer;
    (void)length;
    errno = EAGAIN;
    return -1;
}

int _write(int file, char *buffer, int length)
{
    (void)file;
    (void)buffer;
    return length;
}

void *_sbrk(ptrdiff_t increment)
{
    /* 为 newlib 堆保留主栈底部 1024 B；FreeRTOS 自身使用 heap_4 独立堆。 */
    if (heap_end == NULL) {
        heap_end = &_end;
    }
    char *previous = heap_end;
    const uintptr_t next = (uintptr_t)heap_end + (intptr_t)increment;
    if (next > (uintptr_t)&_estack - 1024U) {
        errno = ENOMEM;
        return (void *)-1;
    }
    heap_end = (char *)next;
    return previous;
}

int _getpid(void)
{
    return 1;
}

int _kill(int pid, int signal)
{
    (void)pid;
    (void)signal;
    errno = EINVAL;
    return -1;
}
