from pathlib import Path
import sys

root = Path(sys.argv[1])

def get(name):
    path = root / name
    return path, path.read_text()

def replace(text, old, new, count=1):
    actual = text.count(old)
    assert actual == count, (old, actual, count)
    return text.replace(old, new)

def bracket(text, stmt, label, count=1):
    indent = stmt[:len(stmt) - len(stmt.lstrip())]
    return replace(text, stmt,
        indent + 'mi8_power_trace("' + label + ' enter", 0);\n' + stmt +
        '\n' + indent + 'mi8_power_trace("' + label + ' done", 0);', count)

decl = 'extern void mi8_power_trace(const char *, int);\n'
file, text = get('bsd/kern/kern_shutdown.c')
text = replace(text, 'extern uint32_t cl_sparse_push_error;', '''extern uint32_t cl_sparse_push_error;
extern void loader_log_putc(char);
void mi8_power_trace(const char *, int);

__attribute__((noinline)) void
mi8_power_trace(const char *stage, int value)
{
    char msg[128];
    snprintf(msg, sizeof(msg), "<mi8-halt> %s %d\\n", stage, value);
    for (const char *p = msg; *p != '\\0'; ++p) {
        loader_log_putc(*p);
    }
}''')
for stmt, name in [
    ('\tIOSystemShutdownNotification(howto, kIOSystemShutdownNotificationStageProcessExit);', 'IOPM process exit'),
    ('\t\tproc_shutdown(TRUE);', 'process exit non-DEXT'),
    ('\t\taudit_shutdown();', 'audit shutdown'),
    ('\t\tIOSystemShutdownNotification(howto, kIOSystemShutdownNotificationStageRootUnmount);', 'IOPM root unmount'),
    ('\t\t\tvfs_unmountall(TRUE);', 'unmount non-system'),
    ('\t\tIOSystemShutdownNotification(howto, kIOSystemShutdownNotificationTerminateDEXTs);', 'IOPM terminate DEXTs'),
    ('\t\tproc_shutdown(FALSE);', 'process exit remaining'),
    ('\t\t\tvfs_unmountall(FALSE);', 'unmount system'),
    ('\tif_down_all();', 'network stop'),
    ('\thost_reboot(host_priv_self(), hostboot_option);', 'host reboot'),
    ('\tproc_rebootscan(sd_callback1, (void *)&sdargs, sd_filt1, (void *)&sfargs);', 'SIGTERM scan'),
    ('\tproc_rebootscan(sd_callback2, (void *)&sdargs, sd_filt2, (void *)&sfargs);', 'SIGKILL scan'),
    ('\tproc_rebootscan(sd_callback3, (void *)&sdargs, sd_filt2, (void *)&sfargs);', 'forced exit scan'),
    ('\ttask_suspend_internal(proc_task(initproc));', 'suspend launchd'),
]:
    text = bracket(text, stmt, name)
# Anchor the standalone sync in the normal path, leaving RB_QUICK untouched.
text = replace(text, '\t\tsync((proc_t)NULL, (void *)NULL, (int *)NULL);\n\n\t\tif (kdebug_enable)', 
    '\t\tmi8_power_trace("sync enter", 0);\n\t\tsync((proc_t)NULL, (void *)NULL, (int *)NULL);\n'
    '\t\tmi8_power_trace("sync done", 0);\n\n\t\tif (kdebug_enable)')
text = replace(text, '\t\t\texit1(p, 1, (int *)NULL);',
    '\t\t\tmi8_power_trace("forced exit pid", proc_getpid(p));\n\t\t\texit1(p, 1, (int *)NULL);\n'
    '\t\t\tmi8_power_trace("forced exit done", 0);')
text = replace(text, '\t\thalt_log_enter("bufferclean",', 
    '\t\tmi8_power_trace("buffers remaining", nbusy);\n\t\thalt_log_enter("bufferclean",')
file.write_text(text)

file, text = get('bsd/kern/kern_xxx.c')
pos = text.index('#include')
text = text[:pos] + decl + text[pos:]
text = replace(text, '\tAUDIT_ARG(cmd, uap->opt);',
    '\tmi8_power_trace("reboot syscall flags", uap->opt);\n\tAUDIT_ARG(cmd, uap->opt);')
file.write_text(text)

file, text = get('osfmk/arm64/psci_smp.c')
insert = '''extern int (*PE_halt_restart)(unsigned int);
extern void mi8_power_trace(const char *, int);

static int
mi8_psci_shutdown(unsigned int type)
{
    if (type != kPEHaltCPU) {
        return -1;
    }
    mi8_power_trace("PSCI SYSTEM_OFF enter", psci_smp_hvc);
    int status = (int)psci_call(0x84000008u, 0, 0, 0);
    mi8_power_trace("PSCI SYSTEM_OFF returned", status);
    return status;
}

'''
text = replace(text, '#include <pexpert/pexpert.h>', '#include <pexpert/pexpert.h>\n#include <IOKit/IOPlatformExpert.h>')
text = replace(text, 'void\npsci_smp_init(void)\n{', insert + '''void
psci_smp_init(void)
{
    int enabled = 0;
    if (PE_parse_boot_argn("mi8_psci_off", &enabled, sizeof(enabled)) && enabled == 1) {
        if (PE_halt_restart == NULL) {
            PE_halt_restart = mi8_psci_shutdown;
            mi8_power_trace("PSCI callback installed", 1);
        } else {
            mi8_power_trace("existing platform callback", 1);
        }
    }''')
file.write_text(text)

file, text = get('bsd/vfs/vfs_subr.c')
pos = text.index('#include')
text = text[:pos] + decl + text[pos:]
text = replace(text, '\tvfs_iterate(VFS_ITERATE_CB_DROPREF | VFS_ITERATE_TAIL_FIRST, unmount_callback, &ui);',
    '\tmi8_power_trace("VFS iterate enter", only_non_system);\n'
    '\tvfs_iterate(VFS_ITERATE_CB_DROPREF | VFS_ITERATE_TAIL_FIRST, unmount_callback, &ui);\n'
    '\tmi8_power_trace("VFS iterate busy", ui.u_busy);\n\tmi8_power_trace("VFS iterate errors", ui.u_errs);')

text = replace(text, '\tint     u_only_non_system;',
    '\tint     u_only_non_system;\n\tint     u_preserve_mi8_mounts;')
text = replace(text, '\tui.u_only_non_system = only_non_system;',
    '\tui.u_only_non_system = only_non_system;\n'
    '\tui.u_preserve_mi8_mounts = 0;\n'
    '\tif (!only_non_system) {\n'
    '\t\tPE_parse_boot_argn("mi8_preserve_shutdown_mounts", &ui.u_preserve_mi8_mounts, sizeof(ui.u_preserve_mi8_mounts));\n'
    '\t}')
if '#include <pexpert/pexpert.h>' not in text:
    text = text.replace(decl, '#include <pexpert/pexpert.h>\n' + decl, 1)
text = replace(text, '\t\tprintf("unmount(%d) %s\\n", uip->u_only_non_system, mntname);',
    '\t\tconst bool devfs = strcmp(mp->mnt_vfsstat.f_fstypename, "devfs") == 0 &&\n'
    '\t\t    strcmp(mntname, "/dev") == 0;\n'
    '\t\tconst bool readonly_darwin_root =\n'
    '\t\t    (mp->mnt_flag & (MNT_ROOTFS | MNT_RDONLY)) == (MNT_ROOTFS | MNT_RDONLY) &&\n'
    '\t\t    strcmp(mp->mnt_vfsstat.f_fstypename, "apfs") == 0 &&\n'
    '\t\t    strcmp(mp->mnt_vfsstat.f_mntfromname, "/dev/ufs_darwin") == 0;\n'
    '\t\tif (uip->u_preserve_mi8_mounts == 1 && (devfs || readonly_darwin_root)) {\n'
    '\t\t\tmi8_power_trace(devfs ? "preserved volatile /dev" : "preserved read-only ufs_darwin root", 0);\n'
    '\t\t\tmount_iterdrop(mp);\n'
    '\t\t\tzfree(ZV_NAMEI, mntname);\n'
    '\t\t\treturn VFS_RETURNED;\n'
    '\t\t}\n'
    '\t\tchar label[112];\n'
    '\t\tsnprintf(label, sizeof(label), "unmount %.42s from %.42s", mntname, mp->mnt_vfsstat.f_mntfromname);\n'
    '\t\tmi8_power_trace(label, uip->u_only_non_system);\n'
    '\t\tprintf("unmount(%d) %s\\n", uip->u_only_non_system, mntname);')
text = replace(text, '\t\terror = dounmount(mp, MNT_FORCE, 1, vfs_context_current());',
    '\t\terror = dounmount(mp, MNT_FORCE, 1, vfs_context_current());\n'
    '\t\tmi8_power_trace("mount unmount result", error);')
file.write_text(text)
