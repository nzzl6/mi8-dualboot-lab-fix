"""Prepare init for a preformatted, writable dipper APFS data volume."""
from pathlib import Path
import sys


def replace_once(source, old, new):
    if source.count(old) != 1:
        raise ValueError(f"Expected one init source anchor: {old!r}")
    return source.replace(old, new)


source = Path(sys.argv[1]).read_text()
source = replace_once(source, "static void\nmount_writable(void)", """static int var_is_apfs;
#define INIT_ENOENT 2

static int
same_link(const char *path, const char *target)
{
    char current[128];
    ssize_t length = readlink(path, current, sizeof(current));
    return length == (ssize_t)strlen(target) &&
        memcmp(current, target, (size_t)length) == 0;
}

static void
mount_writable(void)""")
old = """\tok = mount("ramfs", "/private/var", 0, NULL) == 0;
\tif (!ok) {
\t\tprintf("  mount: %s\\n", strerror(errno));
\t}
\tcheck(ok, "mount a memory filesystem on /private/var");"""
new = """\tconst char *data = boot_arg("var_apfs");
\tvar_is_apfs = data != NULL && strcmp(data, "1") == 0;
\tif (var_is_apfs) {
\t\tok = mount("apfs", "/private/var", 0, (void *)"/dev/ufs_darwin_var,rw") == 0;
\t\tif (!ok) {
\t\t\tprintf("init: /private/var read-write APFS mount failed: %s\\n", strerror(errno));
\t\t\t_exit(1);
\t\t}
\t\tcheck(ok, "mount /private/var from the flash as read-write APFS");
\t} else {
""" + "\n".join("\t" + line for line in old.splitlines()) + "\n\t}"
source = replace_once(source, old, new)
old = """\t\t\tok = mkdir(f[4], mode) == 0 && chmod(f[4], mode) == 0 &&
\t\t\t    chown(f[4], (int)parse_number(f[2], 10), (int)parse_number(f[3], 10)) == 0;"""
source = replace_once(source, old, """\t\t\tif (var_is_apfs && lstat(f[4], &st) == 0) {
\t\t\t\tok = (st.st_mode & S_IFMT) == S_IFDIR;
\t\t\t} else {
""" + "\n".join("\t" + line for line in old.splitlines()) + "\n\t\t\t}")
old = """\t\t\tif (!copy_file(in_image(f[5]), f[4], (int)parse_number(f[1], 8), (int)parse_number(f[2], 10),"""
source = replace_once(source, old, """\t\t\tif ((!var_is_apfs || (lstat(f[4], &st) != 0 && errno == INIT_ENOENT)) &&
\t\t\t    !copy_file(in_image(f[5]), f[4], (int)parse_number(f[1], 8), (int)parse_number(f[2], 10),""")
old = """\t\t\t    symlink("/private/preboot/jb-rw/procursus", "/private/var/jb") == 0) {"""
source = replace_once(source, old, """\t\t\t    (symlink("/private/preboot/jb-rw/procursus", "/private/var/jb") == 0 ||
\t\t\t    (var_is_apfs && same_link("/private/var/jb", "/private/preboot/jb-rw/procursus")))) {""")
source = replace_once(source, "\trestore_var();", "\tif (!var_is_apfs) {\n\t\trestore_var();\n\t}")
Path(sys.argv[2]).write_text(source)
