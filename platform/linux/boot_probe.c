#define _GNU_SOURCE
#include "devices.h"
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/reboot.h>
#include <sys/utsname.h>

static void meminfo(void) {
    FILE *file = fopen("/proc/meminfo", "r");
    char line[200];
    if (!file) { perror("meminfo"); return; }
    while (fgets(line, sizeof line, file)) {
        if (!strncmp(line, "Mem", 3) || !strncmp(line, "SwapTotal:", 10)) fputs(line, stdout);
    }
    fclose(file);
}

static int prove(void) {
    struct utsname u;
    uname(&u);
    printf("PID %d %s %s %s\n", getpid(), u.sysname, u.release, u.machine);
    int result = doodle_devices();
    if (result) perror("devices");
    meminfo();
    int mem = open("/dev/mem", O_RDWR);
    if (mem < 0) { perror("/dev/mem"); return 1; }
    const size_t bank = 32 * 1024 * 1024;
    volatile uint32_t *data = mmap(NULL, bank, PROT_READ | PROT_WRITE, MAP_SHARED, mem, bank);
    close(mem);
    if (data == MAP_FAILED) { perror("mmap"); return 1; }
    for (unsigned i = 0; i < bank / 4; i += 1024) data[i] = 0xa00da000 + i;
    data[bank / 4 - 1] = 0x12345678;
    for (unsigned i = 0; i < bank / 4; i += 1024) {
        if (data[i] != 0xa00da000 + i) { printf("RAM FAIL %u\n", i*4); return 1; }
    }
    printf("RAM pages verified: %u, last word %08x\n", (unsigned)(bank / 4096), data[bank/4-1]);
    if (data[bank / 4 - 1] != 0x12345678) return 1;
    meminfo();
    munmap((void*)data, bank);
    int port = open("/dev/vport0p1", O_RDWR);
    if (port < 0) { perror("open virtio"); return 1; }
    const char payload[] = "Doodle kernel probe\n";
    if (write(port, payload, sizeof payload - 1) != sizeof payload - 1) { perror("write virtio"); return 1; }
    usleep(100000);
    close(port);
    return result;
}

int main(void) {
    setbuf(stdout, NULL);
    int result = prove();
    puts(result ? "DOODLE BOOT FAIL" : "DOODLE BOOT OK");
    reboot(RB_AUTOBOOT);
    for (;;) pause();
}
