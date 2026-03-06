# Implementation detail of rootless sandbox:

The sandbox require two fork:
```
fork() => wait children
  └── setup(1) => fork() => run FUSE
                    └── setup(2) => chroot + exec(untrusted program)
```

## setup(1)
1. unshare(CLONE_NEWUSER): Create user namespace (gains CAP_SYS_ADMIN)
2. write /proc/self/uid_map: Map container UID → host UID
3. write /proc/self/setgroups "deny": Required before gid_map
4. write /proc/self/gid_map: Map container GID → host GID
5. setuid/setgid: Remap to mapped user
6. unshare(CLONE_NEWNS): Create mount namespace

## setup(2)
1. poll FUSE exists + is readable
2. prepare devFS
    1. create /rootfs/dev
    2. mount tmpfs at /rootfs/dev
    3. bind mount whitelisted devices: null, zero, urandom, random, tty, ptmx
    4. mount devpts at /rootfs/dev/pts
3. bind mount /proc at /rootfs/proc
4. chroot
5. Create /tmp
6. Symlink /dev/fd => /proc/self/fd
7. chdir(cwd)
8. apply other isolation if needed
9. apply_seccomp_filter
10. drop_capabilities
11. exec(user program)

## Important Note
1. FUSE need to run under same user NS
2. bind mount without root work under same user NS if both target and destination are accessible to the user.
3. The initial fork is required otherwise shell might sandbox itself when calling the sandbox.
