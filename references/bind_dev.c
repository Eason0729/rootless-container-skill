/*
 * Bind mount /dev into sandbox rootfs
 * Simplified example - not production ready
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>

#define MAX_PATH 512

int bind_mount(const char *src, const char *dst) {
    /* Create destination if needed */
    struct stat st;
    if (stat(dst, &st) < 0) {
        /* Try to create as empty file */
        int fd = open(dst, O_CREAT | O_WRONLY, 0666);
        if (fd >= 0) close(fd);
    }

    if (mount(src, dst, NULL, MS_BIND, NULL) < 0) {
        fprintf(stderr, "bind mount %s -> %s failed: %s\n",
                src, dst, strerror(errno));
        return -1;
    }
    printf("Bound: %s -> %s\n", src, dst);
    return 0;
}

int prepare_dev(const char *rootfs) {
    char path[MAX_PATH];
    int ret = 0;

    /* Create /dev directory in rootfs */
    snprintf(path, sizeof(path), "%s/dev", rootfs);
    mkdir(path, 0755);

    /* Mount tmpfs at /dev */
    if (mount("tmpfs", path, "tmpfs", MS_NOSUID | MS_RDONLY, "mode=755") < 0) {
        perror("mount tmpfs /dev");
        return -1;
    }
    printf("Mounted tmpfs at %s\n", path);

    /* Bind mount device nodes */
    const char *devices[] = {
        "null", "zero", "urandom", "random",
        "tty", "ptmx", NULL
    };

    for (int i = 0; devices[i]; i++) {
        snprintf(path, sizeof(path), "%s/dev/%s", rootfs, devices[i]);

        /* Create empty file at destination */
        int fd = open(path, O_CREAT | O_WRONLY, 0666);
        if (fd >= 0) close(fd);

        char src[MAX_PATH];
        snprintf(src, sizeof(src), "/dev/%s", devices[i]);

        if (bind_mount(src, path) < 0) {
            ret = -1;
        }
    }

    /* Mount devpts for PTY support */
    snprintf(path, sizeof(path), "%s/dev/pts", rootfs);
    mkdir(path, 0755);

    if (mount("devpts", path, "devpts", 0, "mode=620,gid=5,ptmxmode=000") < 0) {
        perror("mount devpts");
        /* Non-fatal */
    } else {
        printf("Mounted devpts at %s\n", path);
    }

    return ret;
}

int prepare_proc(const char *rootfs) {
    char path[MAX_PATH];

    snprintf(path, sizeof(path), "%s/proc", rootfs);
    mkdir(path, 0555);

    /* Bind mount /proc recursively */
    if (mount("/proc", path, NULL, MS_BIND | MS_REC, NULL) < 0) {
        perror("mount /proc");
        return -1;
    }
    printf("Bound /proc to %s\n", path);

    return 0;
}

int main(int argc, char *argv[]) {
    const char *rootfs = "/tmp/sandbox/rootfs";

    if (argc > 1) {
        rootfs = argv[1];
    }

    printf("Preparing sandbox at %s\n", rootfs);

    if (prepare_dev(rootfs) < 0) {
        fprintf(stderr, "Failed to prepare /dev\n");
        return 1;
    }

    if (prepare_proc(rootfs) < 0) {
        fprintf(stderr, "Failed to prepare /proc\n");
        return 1;
    }

    printf("Sandbox /dev and /proc ready\n");
    return 0;
}
