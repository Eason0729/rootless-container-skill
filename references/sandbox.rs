//! Three-process fork pattern for rootless sandbox
//! Simplified example - not production ready

use nix::unistd::{fork, pipe, write, ForkResult, Pid};
use std::os::unix::io::{AsRawFd, FromRawFd};
use std::process::{Command, Stdio};

fn main() {
    let (read_fd, write_fd) = pipe().expect("pipe failed");

    match unsafe { fork() }.expect("fork failed") {
        ForkResult::Child => {
            drop(read_fd);

            // === PHASE 1: Setup user + mount namespace ===
            setup_user_namespace().expect("user namespace failed");
            setup_mount_namespace().expect("mount namespace failed");

            // === FORK for FUSE ===
            match unsafe { fork() }.expect("fork for fuse failed") {
                ForkResult::Child => {
                    // Grandchild: FUSE daemon (runs forever)
                    run_fuse_daemon();
                    unreachable!("FUSE never exits");
                }
                ForkResult::Parent { .. } => {
                    // === PHASE 2: Wait FUSE, chroot, exec ===
                    wait_fuse_ready();
                    prepare_dev_and_proc();
                    chroot_into_sandbox();
                    apply_seccomp_filter();
                    drop_capabilities();

                    write(write_fd, b"READY").expect("write ready failed");
                    drop(write_fd);

                    exec_user_program(&["bash"]);
                }
            }
        }
        ForkResult::Parent { child } => {
            drop(write_fd);
            wait_for_child_ready(read_fd);
            drop(read_fd);

            let status = nix::sys::wait::waitpid(child, None).expect("wait failed");
            std::process::exit(exit_code(status));
        }
    }
}

fn setup_user_namespace() -> Result<(), std::io::Error> {
    use std::fs::File;
    use std::io::Write;

    unsafe {
        if libc::unshare(libc::CLONE_NEWUSER) != 0 {
            return Err(std::io::Error::last_os_error());
        }
    }

    let uid = unsafe { libc::geteuid() };
    let gid = unsafe { libc::getegid() };

    // uid_map: container root (0) -> host uid
    let mut f = File::create("/proc/self/uid_map")?;
    f.write_all(format!("0 {} 1\n", uid).as_bytes())?;

    // setgroups deny (required before gid_map)
    let mut f = File::create("/proc/self/setgroups")?;
    f.write_all(b"deny")?;

    // gid_map: container root (0) -> host gid
    let mut f = File::create("/proc/self/gid_map")?;
    f.write_all(format!("0 {} 1\n", gid).as_bytes())?;

    // Become root inside namespace
    unsafe {
        libc::setuid(0);
        libc::setgid(0);
    }

    Ok(())
}

fn setup_mount_namespace() -> Result<(), std::io::Error> {
    unsafe {
        if libc::unshare(libc::CLONE_NEWNS) != 0 {
            return Err(std::io::Error::last_os_error());
        }
    }
    Ok(())
}

fn run_fuse_daemon() {
    // In reality: spawn FUSE mount here
    // FUSE daemon runs in this process forever
    loop {
        std::thread::sleep(std::time::Duration::from_secs(86400));
    }
}

fn wait_fuse_ready() {
    let fuse_root = std::path::Path::new("/tmp/sandbox-mount/rootfs");
    for _ in 0..50 {
        if fuse_root.exists() {
            std::thread::sleep(std::time::Duration::from_millis(100));
            return;
        }
        std::thread::sleep(std::time::Duration::from_millis(100));
    }
}

fn prepare_dev_and_proc() {
    let rootfs = std::path::Path::new("/tmp/sandbox-mount/rootfs");

    // Create /dev
    let dev = rootfs.join("dev");
    std::fs::create_dir_all(&dev).ok();
    unsafe {
        libc::mount(
            std::ffi::CString::new("tmpfs").unwrap().as_ptr(),
            dev.to_str().unwrap().as_ptr() as *const libc::c_char,
            std::ffi::CString::new("tmpfs").unwrap().as_ptr(),
            0,
            std::ffi::CString::new("mode=755").unwrap().as_ptr() as *const libc::c_void,
        );
    }

    // Bind mount /dev/null, /dev/zero, etc.
    let devices = ["null", "zero", "urandom", "random"];
    for name in devices {
        let target = dev.join(name);
        std::fs::File::create(&target).ok();
        unsafe {
            libc::mount(
                format!("/dev/{}", name).as_ptr() as *const libc::c_char,
                target.to_str().unwrap().as_ptr() as *const libc::c_char,
                std::ptr::null(),
                libc::MS_BIND,
                std::ptr::null(),
            );
        }
    }
}

fn chroot_into_sandbox() {
    let rootfs = std::path::Path::new("/tmp/sandbox-mount/rootfs");
    unsafe {
        libc::chroot(rootfs.to_str().unwrap().as_ptr());
    }
    std::env::set_current_dir("/").ok();
}

fn apply_seccomp_filter() {
    // In reality: use libseccomp crate
    // Block: mount, umount, reboot, init_module, etc.
}

fn drop_capabilities() {
    const CAPS: &[u32] = &[
        16, // CAP_SYS_MODULE
        17, // CAP_SYS_RAWIO
        18, // CAP_SYS_CHROOT
        21, // CAP_SYS_ADMIN
        27, // CAP_MKNOD
    ];

    for &cap in CAPS {
        unsafe {
            libc::prctl(libc::PR_CAPBSET_DROP, cap as libc::c_ulong, 0, 0, 0);
        }
    }
}

fn exec_user_program(args: &[&str]) {
    Command::new(args[0]).args(&args[1..]).exec();
}

fn wait_for_child_ready(fd: std::os::unix::io::RawFd) {
    use std::io::{BufRead, BufReader, Read};

    let mut reader = BufReader::new(unsafe { std::fs::File::from_raw_fd(fd) });
    let mut line = String::new();
    reader.read_line(&mut line).ok();
    if line.contains("READY") {
        println!("Child is ready");
    }
}

fn exit_code(status: nix::sys::wait::WaitStatus) -> i32 {
    match status {
        nix::sys::wait::WaitStatus::Exited(_, code) => code,
        nix::sys::wait::WaitStatus::Signaled(_, sig, _) => 128 + sig as i32,
        _ => 1,
    }
}
