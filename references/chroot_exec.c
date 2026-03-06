/*
 * Chroot and exec user program
 * Simplified example - not production ready
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <sys/mount.h>

int enter_sandbox(const char *rootfs, char *const argv[]) {
    char proc_dir[512];
    char dev_dir[512];

    /* Create and bind mount /proc */
    snprintf(proc_dir, sizeof(proc_dir), "%s/proc", rootfs);
    mkdir(proc_dir, 0555);

    if (mount("/proc", proc_dir, NULL, MS_BIND | MS_REC, NULL) < 0) {
        perror("mount /proc");
        return -1;
    }

    /* Create and bind mount /dev */
    snprintf(dev_dir, sizeof(dev_dir), "%s/dev", rootfs);
    mkdir(dev_dir, 0755);

    /* Note: in real code, also bind mount /dev/null, /dev/zero, etc. */
    if (mount("/dev", dev_dir, NULL, MS_BIND, NULL) < 0) {
        perror("mount /dev");
        return -1;
    }

    /* Chroot into rootfs */
    if (chroot(rootfs) < 0) {
        perror("chroot");
        return -1;
    }

    /* Change to project directory (or root) */
    chdir("/");

    /* Clear environment */
    clearenv();

    /* Set minimal environment */
    setenv("PATH", "/usr/local/sbin:/usr/local/bin:/usr/bin:/bin", 1);
    setenv("HOME", "/root", 1);
    setenv("USER", "root", 1);

    printf("Entering sandbox: chroot=%s\n", rootfs);

    /* Execute program */
    execvp(argv[0], argv);
    perror("execvp");
    return -1;
}

int main(int argc, char *argv[]) {
    const char *rootfs = "/tmp/sandbox/rootfs";
    char *cmd[] = { "bash", NULL };

    if (argc > 1) {
        rootfs = argv[1];
    }
    if (argc > 2) {
        cmd[0] = argv[2];
        cmd[1] = NULL;
    }

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        /* Child: enter sandbox and exec */
        _exit(enter_sandbox(rootfs, cmd));
    }

    /* Parent: wait for child */
    int status;
    waitpid(pid, &status, 0);

    if (WIFEXITED(status)) {
        printf("Child exited with code %d\n", WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        printf("Child killed by signal %d\n", WTERMSIG(status));
    }

    return 0;
}
