"""Stage the dipper UFS data slice in a disposable kernel build."""
from pathlib import Path
import sys


def replace_once(source, old, new):
    if source.count(old) != 1:
        raise ValueError(f"Expected one UFS source anchor: {old!r}")
    return source.replace(old, new)


path = Path(sys.argv[1])
source = path.read_text()
slice_source = Path(__file__).with_name("dipper_var_ufs.inc").read_text()

# Version 4 requires its firmware to return cache-flush failures to the kernel.
# A legacy loader must not be used for the new writable filesystem.
source = replace_once(source, "#define BLOCK_VERSION      3", "#define BLOCK_VERSION      4")
anchor = "static int\nufs_open(dev_t dev, int flags, __unused int devtype, __unused proc_t p)\n{\n"
source = replace_once(source, anchor, slice_source + "\n" + anchor +
    "\tif (dipper_var_device(dev)) {\n\t\treturn 0;\n\t}\n")
anchor = "\tint error;\n\n\tif (!ufs_ready || part >= ufs_parts) {\n\t\tbuf_seterror(bp, ENXIO);"
source = replace_once(source, anchor,
    "\tint error;\n\n\tif (dipper_var_device(buf_device(bp))) {\n"
    "\t\tdipper_var_strategy(bp);\n\t\treturn;\n\t}\n\n"
    "\tif (!ufs_ready || part >= ufs_parts) {\n\t\tbuf_seterror(bp, ENXIO);")
anchor = "\tuint32_t part = (uint32_t)minor(dev), native;\n"
source = replace_once(source, anchor, anchor +
    "\n\tif (dipper_var_device(dev)) {\n\t\treturn dipper_var_ioctl(cmd, data);\n\t}\n")
anchor = "\treturn ufs_ready && part < ufs_parts ? (int)ufs_bsize[part] : -1;"
source = replace_once(source, anchor,
    "\tif (dipper_var_device(dev)) {\n\t\treturn (int)dipper_var_block_size;\n\t}\n" + anchor)
anchor = "\tcheck = 0;\n\tmemset(ufs_lun, 0xff, sizeof(ufs_lun));"
source = replace_once(source, anchor, """\tcheck = 0;
\tif (ufs_write_part >= 0 && ufs_page->write_first == UFS_WRITE_FIRST &&
\t    ufs_part_bytes((uint32_t)ufs_write_part) > DIPPER_VAR_BASE &&
\t    PE_parse_boot_argn("var_apfs", &check, sizeof(check)) && check == 1) {
\t\tdipper_var_enabled = devfs_make_node(makedev(ufs_bmajor, DIPPER_VAR_MINOR),
\t\t    DEVFS_BLOCK, UID_ROOT, GID_OPERATOR, 0640, "ufs_darwin_var") != NULL;
\t}

""" + anchor)
path.write_text(source)
