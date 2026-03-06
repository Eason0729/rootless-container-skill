# Rootless Linux Sandbox Skill

A skill for creating, implementing, or explaining modern Linux rootless sandboxes for safely running untrusted code without root privileges.

## Overview

This skill covers building a rootless sandbox using:
- Linux namespaces (user namespace, mount namespace)
- FUSE overlay filesystems
- Seccomp filtering
- Capability dropping

## Architecture

The sandbox uses a three-process fork pattern:
```
fork() => wait children
  └── setup(1) => fork() => run FUSE
                    └── setup(2) => chroot + exec(untrusted program)
```

### Setup Phase 1 (Parent Process)
1. `unshare(CLONE_NEWUSER)` - Create user namespace
2. Write `/proc/self/uid_map` - Map container UID to host UID
3. Write `/proc/self/setgroups "deny"` - Required before gid_map
4. Write `/proc/self/gid_map` - Map container GID to host GID
5. `setuid/setgid` - Remap to mapped user
6. `unshare(CLONE_NEWNS)` - Create mount namespace

### Setup Phase 2 (Child Process)
1. Poll FUSE exists and is readable
2. Prepare devFS (tmpfs, bind mounts for null/zero/urandom/random/tty/ptmx, devpts)
3. Bind mount `/proc`
4. `chroot`
5. Create `/tmp`, symlink `/dev/fd`
6. Apply seccomp filter
7. Drop capabilities
8. `exec(user program)`

## Files

- `SKILL.md` - Skill definition and instructions
- `references/sandbox.rs` - Rust sandbox implementation
- `references/namespace.c` - C namespace setup
- `references/bind_dev.c` - C device binding
- `references/chroot_exec.c` - C chroot execution
- `human-reviewed.md` - Human-reviewed evaluation results
- `LICENSE` - MIT License

## Usage

This skill triggers when users ask about:
- User namespaces
- FUSE overlay
- Seccomp filters
- Capability dropping
- Process isolation
- Rootless containers
- CLONE_NEWUSER/CLONE_NEWNS
- Overlayfs without root
- Sandboxing untrusted code

## Requirements

- Linux kernel with user namespace support
- FUSE (libfuse)
- Rust (for Rust implementation)
- Rootless operation (no actual root required)
