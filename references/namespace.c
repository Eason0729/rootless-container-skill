/*
 * Rootless sandbox - User namespace setup
 * gcc -o sandbox sandbox.c
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <sched.h>
#include <string.h>
#include <sys/wait.h>

int setup_user_namespace(uid_t host_uid, gid_t host_gid, int run_as_root) {
    /* Create user namespace */
    if (unshare(CLONE_NEWUSER) < 0) {
        perror("unshare(CLONE_NEWUSER)");
        return -1;
    }

    /* Map container UID -> host UID */
    char uid_map[64];
    if (run_as_root) {
        snprintf(uid_map, sizeof(uid_map), "0 %d 1\n", host_uid);
    } else {
        snprintf(uid_map, sizeof(uid_map), "%d %d 1\n", host_uid, host_uid);
    }

    int fd = open("/proc/self/uid_map", O_WRONLY);
    if (fd < 0) {
        perror("open uid_map");
        return -1;
    }
    write(fd, uid_map, strlen(uid_map));
    close(fd);

    /* Deny setgroups (required before gid_map) */
    fd = open("/proc/self/setgroups", O_WRONLY);
    if (fd < 0) {
        perror("open setgroups");
        return -1;
    }
    write(fd, "deny", 4);
    close(fd);

    /* Map container GID -> host GID */
    char gid_map[64];
    if (run_as_root) {
        snprintf(gid_map, sizeof(gid_map), "0 %d 1\n", host_gid);
    } else {
        snprintf(gid_map, sizeof(gid_map), "%d %d 1\n", host_gid, host_gid);
    }

    fd = open("/proc/self/gid_map", O_WRONLY);
    if (fd < 0) {
        perror("open gid_map");
        return -1;
    }
    write(fd, gid_map, strlen(gid_map));
    close(fd);

    /* Become root inside namespace */
    if (run_as_root) {
        setuid(0);
        setgid(0);
    }

    printf("User namespace ready. UID=%d GID=%d\n", getuid(), getgid());
    return 0;
}

int setup_mount_namespace(void) {
    if (unshare(CLONE_NEWNS) < 0) {
        perror("unshare(CLONE_NEWNS)");
        return -1;
    }
    printf("Mount namespace ready\n");
    return 0;
}

int main(int argc, char *argv[]) {
    uid_t uid = geteuid();
    gid_t gid = getegid();

    printf("Starting as UID=%d GID=%d\n", uid, gid);

    /* Setup user namespace */
    if (setup_user_namespace(uid, gid, 1) < 0) {
        fprintf(stderr, "Failed to setup user namespace\n");
        return 1;
    }

    /* Setup mount namespace */
    if (setup_mount_namespace() < 0) {
        return 1;
    }

    printf("Namespaces created. Now root inside: UID=%d\n", getuid());

    /* Execute shell or command */
    if (argc > 1) {
        execvp(argv[1], &argv[1]);
        perror("execvp");
    } else {
        execlp("bash", "bash", NULL);
        perror("execlp");
    }

    return 0;
}
