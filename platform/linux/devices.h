#pragma once

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <unistd.h>

// Linux PID 1 only. Tiny Core does not include devtmpfs. virtio-ports uses
// dynamic majors, so wait for the host's port and ask sysfs for its dev_t.
static inline int doodle_devices(void) {
    if (mount("proc", "/proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL) && errno != EBUSY) return -1;
    if (mount("sysfs", "/sys", "sysfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL) && errno != EBUSY) return -1;
    static const char *const modules[] = {
        "/modules/virtio.ko", "/modules/virtio_ring.ko",
        "/modules/virtio_pci_legacy_dev.ko", "/modules/virtio_pci_modern_dev.ko",
        "/modules/virtio_pci.ko", "/modules/virtio_console.ko"
    };
    for (unsigned i = 0; i < sizeof(modules)/sizeof(*modules); ++i) {
        int fd = open(modules[i], O_RDONLY | O_CLOEXEC);
        if (fd < 0) return -1;
        int result = (int)syscall(SYS_finit_module, fd, "", 0);
        int error = errno;
        close(fd);
        if (result < 0 && error != EEXIST) {
            fprintf(stderr, "module %s, errno %d\n", modules[i], error);
            errno = error;
            return -1;
        }
        unlink(modules[i]);
    }
    for (unsigned attempt = 0; attempt < 300; ++attempt) {
        FILE *f = fopen("/sys/class/virtio-ports/vport0p1/dev", "r");
        if (f != NULL) {
            unsigned ma = 0, mi = 0;
            int n = fscanf(f, "%u:%u", &ma, &mi);
            fclose(f);
            if (n != 2 || !ma) { errno = EIO; return -1; }
            return mknod("/dev/vport0p1", S_IFCHR | 0600, makedev(ma, mi));
        }
        usleep(10000);
    }
    errno = ETIMEDOUT;
    return -1;
}
