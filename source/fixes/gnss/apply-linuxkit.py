"""Install the GNSS host-device adapter into the pinned LinuxKit source."""
import argparse
from pathlib import Path
import subprocess

COMMIT = "628e71ded1f042e9ec34fe3adab828f1d767654d"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    args = parser.parse_args()
    root = args.source.resolve()
    revision = subprocess.check_output(["git", "-C", str(root), "rev-parse", "HEAD"], text=True).strip()
    if revision != COMMIT:
        raise SystemExit(f"Unsupported ios-linuxkit revision {revision}")
    changes = {
        "kernel/poll.c": [
            ("    // a system call can only take 6 parameters, so the last two need to be passed as a pointer to a struct",
             "    if (sigmask_addr == 0)\n"
             "        return select_common(nfds, readfds_addr, writefds_addr, exceptfds_addr, timeout_ts_addr, \"pselect\");\n"
             "    // a system call can only take 6 parameters, so the last two need to be passed as a pointer to a struct"),
        ],
        "fs/poll.c": [
            ("        // wait for a ready notification",
             "        extern bool mi8_gnss_raw_fd(struct fd *);\n"
             "        bool gnss_wait = false;\n"
             "        list_for_each_entry(&poll_->poll_fds, poll_fd, fds) {\n"
             "            if ((poll_fd->types & POLL_READ) && mi8_gnss_raw_fd(poll_fd->fd)) gnss_wait = true;\n"
             "        }\n"
             "        // wait for a ready notification"),
            ("        current->blocking = true;\n        do {\n            err = real_poll_wait",
             "        struct timespec gnss_tick = {.tv_sec = 0, .tv_nsec = 10000000};\n"
             "        if (gnss_wait && (!timeout || timeout->tv_sec > 0 || timeout->tv_nsec > gnss_tick.tv_nsec))\n"
             "            wait_timeout = &gnss_tick;\n"
             "        current->blocking = true;\n        do {\n            err = real_poll_wait"),
            ("        if (err == 0) {\n            // timed out and still nobody is ready",
             "        if (err == 0 && wait_timeout == &gnss_tick) {\n"
             "            if (timeout && (timeout->tv_nsec -= gnss_tick.tv_nsec) < 0) {\n"
             "                timeout->tv_sec--; timeout->tv_nsec += 1000000000;\n"
             "            }\n"
             "            continue;\n"
             "        }\n"
             "        if (err == 0) {\n            // timed out and still nobody is ready"),
        ],
        "kernel/mmap.c": [
            ("#include <string.h>", "#include <string.h>\n#include <stdio.h>\n#include <stdlib.h>"),
            ("    addr_t res = do_mmap(addr, len, prot, flags, fd_no, (dword_t)offset);\n"
             "    write_wrunlock(&current->mem->lock);\n"
             "    return res;",
             "    addr_t res = do_mmap(addr, len, prot, flags, fd_no, (dword_t)offset);\n"
             "    write_wrunlock(&current->mem->lock);\n"
             "    if (getenv(\"MI8_GNSS_ANDROID\") && (int64_t)res < 0)\n"
             "        fprintf(stderr, \"mi8gnss-mmap: len=%llu flags=%#x prot=%#x result=%lld\\n\",\n"
             "                (unsigned long long)len, flags, prot, (long long)(int64_t)res);\n"
             "    return res;"),
        ],
        "fs/real.c": [
            ("        lock_fchdir(mount->root_fd);\n"
             "        err = mkfifo(fix_path(path), mode & ~S_IFMT);\n"
             "        unlock_fchdir();",
             "        err = mkfifoat(mount->root_fd, fix_path(path), mode & ~S_IFMT);\n"
             "        if (err < 0 && getenv(\"MI8_GNSS_ANDROID\")) {\n"
             "            int saved = errno;\n"
             "            fprintf(stderr, \"mi8gnss-runtime: named pipe errno=%d\\n\", saved);\n"
             "            errno = saved;\n"
             "        }"),
            ("    int fd_no = openat(mount->root_fd, fix_path(path), real_flags, mode);",
             "    // Device placeholders live on read-only APFS. dev_open receives the original flags.\n"
             "    if (mi8_gnss_devnum(path)) real_flags = O_RDONLY | O_NOFOLLOW;\n"
             "    int fd_no = openat(mount->root_fd, fix_path(path), real_flags, mode);"),
            ("static dev_t_ realfs_devnum_for_path(const char *path) {",
             "extern dev_t_ mi8_gnss_devnum(const char *path);\n"
             "static dev_t_ realfs_devnum_for_path(const char *path) {\n"
             "    dev_t_ gnss = mi8_gnss_devnum(path);\n"
             "    if (gnss) return gnss;"),
        ],
        "main.c": [
            ("        int err = fakefs_bind_mount(linux_path, host_path, read_only);",
             "        int err;\n"
             "        if (getenv(\"MI8_GNSS_ANDROID\") && !strcmp(linux_path, \"/tmp\") &&\n"
             "            !strncmp(host_path, \"/private/var/tmp/mi8-gnss\", 25) && !read_only) {\n"
             "            err = do_mount(&realfs, host_path, linux_path, \"\", 0);\n"
             "            fprintf(stderr, \"mi8gnss-runtime: realfs scratch mount=%d\\n\", err);\n"
             "            if (err < 0) exit(1);\n"
             "        } else {\n"
             "            err = fakefs_bind_mount(linux_path, host_path, read_only);\n"
             "        }"),
            ("    task_run_current();", "    extern int mi8_gnss_register_devices(void);\n"
             "    if (mi8_gnss_register_devices() < 0) {\n"
             "        fputs(\"GNSS device registration failed\\n\", stderr);\n"
             "        return 1;\n    }\n    task_run_current();"),
            ('    append_boot_env(envp, sizeof(envp), &p, "HOME=/root");',
             '    append_boot_env(envp, sizeof(envp), &p, "HOME=/root");\n'
             '    const char *android = getenv("MI8_GNSS_ANDROID");\n'
             '    if (android && !strcmp(android, "1")) {\n'
             '        append_boot_env(envp, sizeof(envp), &p, "ANDROID_ROOT=/system");\n'
             '        append_boot_env(envp, sizeof(envp), &p, "ANDROID_DATA=/data");\n'
             '        append_boot_env(envp, sizeof(envp), &p, "LD_LIBRARY_PATH=/system/lib64:/vendor/lib64:/system/apex/com.android.runtime.release/lib64/bionic:/system/apex/com.android.runtime.release/lib64:/system/lib64/vndk-sp-29:/system/lib64/vndk-29");\n'
             '    }'),
        ],
        "xX_main_Xx.h": [
            ("    tty_drivers[TTY_CONSOLE_MAJOR] = &real_tty_driver;",
             "    if (getenv(\"MI8_GNSS_ANDROID\"))\n"
             "        fprintf(stderr, \"mi8gnss-runtime: guest ELF mapped %s entry=%#llx\\n\",\n"
             "                argv[optind], (unsigned long long)current->cpu.pc);\n"
             "    tty_drivers[TTY_CONSOLE_MAJOR] = &real_tty_driver;"),
        ],
        "fs/generic.c": [
            ("#include <stdlib.h>", "#include <stdlib.h>\n#include <stdio.h>"),
            ("    struct mount *mount = find_mount_and_trim_path(path);\n    struct fd *fd = mount->fs->open(mount, path, flags, mode);",
             "    if (getenv(\"MI8_GNSS_ANDROID\") &&\n"
             "        (!strncmp(path, \"/dev/\", 5) || !strncmp(path, \"/vendor/\", 8) ||\n"
             "         !strcmp(path, \"/system/bin/linker64\")))\n"
             "        fprintf(stderr, \"mi8gnss-runtime: guest open %s\\n\", path);\n"
             "    struct mount *mount = find_mount_and_trim_path(path);\n    struct fd *fd = mount->fs->open(mount, path, flags, mode);"),
        ],
        "meson.build": [
            ("cc = meson.get_compiler('c')", "cc = meson.get_compiler('c')\n"
             "if host_machine.system() == 'darwin'\n"
             "    add_project_arguments('-D_XOPEN_SOURCE=700', '-D_DARWIN_C_SOURCE', language: 'c')\n"
             "endif"),
            ("        'fs/dyndev.c',", "        'fs/dyndev.c',\n        'fs/mi8_gnss.c',"),
            ("    if not meson.is_cross_build()\n        executable('ish', ['main.c'], dependencies: ish)\n    endif",
             "    executable('ish', ['main.c'], dependencies: ish)"),
            ("sqlite3 = dependency('sqlite3')", "sqlite3 = cc.find_library('sqlite3')"),
        ],
    }
    outputs = {}
    for relative, replacements in changes.items():
        file = root / relative
        text = file.read_text(encoding="utf-8")
        for old, new in replacements:
            if new in text:
                continue
            if text.count(old) != 1:
                raise SystemExit(f"Unexpected source anchor in {relative}: {old}")
            text = text.replace(old, new, 1)
        outputs[file] = text
    outputs[root / "fs/mi8_gnss.c"] = Path(__file__).with_name("linuxkit_devices.c").read_text(encoding="utf-8")
    for file, text in outputs.items():
        file.write_text(text, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()



