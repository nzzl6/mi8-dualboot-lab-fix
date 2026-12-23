#!/usr/bin/env python3
"""Add data-partition app installation to the dipper init source.

Applied to init.c after storage/prepare-init.py (which makes /private/var the
read-write APFS slice on the phone's flash).  Adds, before launchd starts:

  * a one-time copy of any bundle in /redwood/appstage to the persistent data
    partition at /private/var/RedwoodApps (a bundle already there is kept:
    the data volume copy always wins, so a reboot never re-installs or
    downgrades it);
  * a read-only MNT_UNION bindfs of /private/var/RedwoodApps over
    /Applications when the store is not empty.

The bundles therefore live on the flash data slice (ufs_darwin_var), not in
the RAM boot image.  LaunchServices walks /Applications at every boot, which
is how the apps appear on the home screen without installd or a uicache.
"""
from pathlib import Path
import sys

if len(sys.argv) != 3:
    raise SystemExit("usage: prepare-init-apps.py IN_INIT.C OUT_INIT.C")

source = Path(sys.argv[1]).read_text()

if "RedwoodApps" in source:
    raise SystemExit("init source already has the data-partition app support")

helpers = r'''
/*
 * Applications installed on the flash data volume.
 *
 * /private/var is the read-write APFS slice of darwin (ufs_darwin_var) when
 * var_apfs=1.  /private/var/RedwoodApps holds application bundles; each boot
 * lays them over the read-only iOS /Applications with a read-only union
 * mount, before launchd starts, like the system's own applications.  A
 * bundle carried in the boot image's /redwood/appstage is copied there once,
 * so the installed app lives on flash, not in RAM, and survives a reboot of
 * the machine.
 */
static int
redwood_app_copy(const char *from, const char *to)
{
	int files = 0;

	return copy_tree(from, to, &files) ? files : -1;
}

static void
mount_data_apps(void)
{
	static const char *const store = "/private/var/RedwoodApps";
	static const char *const stage = "/redwood/appstage";
	static char buf[4096], from[512], to[512];
	struct stat st;
	off_t pos = 0;
	ssize_t n;
	int fd, installed = 0, apps = 0, mounted = 0, ok = 1;

	if (stat(store, &st) != 0) {
		if (mkdir(store, 0755) != 0 && errno != 17 /* EEXIST */) {
			printf("  RedwoodApps: %s: %s\n", store, strerror(errno));
			return;
		}
	} else if ((st.st_mode & S_IFMT) != S_IFDIR) {
		printf("  RedwoodApps: %s is not a directory\n", store);
		return;
	}

	/* First boot of an install image: bundles in appstage go to the data volume. */
	fd = open(stage, O_RDONLY | O_DIRECTORY, 0);
	while (fd >= 0 && (n = getdirentries(fd, buf, sizeof(buf), &pos)) > 0) {
		for (char *p = buf; p < buf + n;) {
			struct dirent *de = (struct dirent *)(void *)p;
			size_t len = de->d_namlen;

			if (de->d_reclen == 0) {
				break;
			}
			p += de->d_reclen;
			if (len < 5 || len >= 200 || strncmp(de->d_name + len - 4, ".app", 4) != 0) {
				continue;
			}
			strcpy(from, stage);
			strcpy(from + strlen(from), "/");
			strcpy(from + strlen(from), de->d_name);
			strcpy(to, store);
			strcpy(to + strlen(to), "/");
			strcpy(to + strlen(to), de->d_name);
			if (lstat(to, &st) == 0) {
				continue;       /* already on the data volume: keep that copy */
			}
			if (redwood_app_copy(from, to) < 0) {
				printf("  install %s: failed\n", de->d_name);
				ok = 0;
			} else {
				printf("  installed %s on the data volume\n", de->d_name);
				installed++;
			}
		}
	}
	if (fd >= 0) {
		close(fd);
	}

	/* Count what the store holds now, including what was just installed. */
	fd = open(store, O_RDONLY | O_DIRECTORY, 0);
	pos = 0;
	while (fd >= 0 && (n = getdirentries(fd, buf, sizeof(buf), &pos)) > 0) {
		for (char *p = buf; p < buf + n;) {
			struct dirent *de = (struct dirent *)(void *)p;
			size_t len = de->d_namlen;

			if (de->d_reclen == 0) {
				break;
			}
			p += de->d_reclen;
			if (len > 4 && len < 200 && strcmp(de->d_name + len - 4, ".app") == 0) {
				apps++;
			}
		}
	}
	if (fd >= 0) {
		close(fd);
	}
	printf("  RedwoodApps: %d app bundle(s), %d installed this boot\n", apps, installed);
	check(installed >= 0 && ok, "install the staged application on the data volume");
	if (apps > 0) {
		mounted = mount("bindfs", "/Applications", MNT_RDONLY | MNT_UNION, (void *)store) == 0;
		if (!mounted) {
			printf("  bindfs %s on /Applications, union: %s\n", store, strerror(errno));
		}
		check(mounted, "the data volume's applications over /Applications, as a union");
	}
}
'''

anchor = "\nstatic void\nmount_writable(void)\n"
if source.count(anchor) != 1:
    raise SystemExit("init.c: expected one mount_writable definition")
source = source.replace(anchor, helpers + anchor, 1)

call_anchor = "\tshow_system();\n\tmount_writable();\n"
if source.count(call_anchor) != 1:
    raise SystemExit("init.c: expected one mount_writable call in main")
source = source.replace(call_anchor, call_anchor + "\tmount_data_apps();\n", 1)

Path(sys.argv[2]).write_text(source)
print("prepare-init-apps: data-partition RedwoodApps support added")
