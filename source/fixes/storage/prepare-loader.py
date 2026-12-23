"""Prepare the paired loader that enforces durable write acknowledgments."""
from pathlib import Path
import os
import re
import sys

path = Path(sys.argv[1])
source = path.read_text()
if os.environ.get("MI8_LARGE_BOOT_LOG") == "1":
    old_buffer = "static char out_buf[2 * 1024 * 1024];"
    if source.count(old_buffer) != 1:
        raise ValueError("Unexpected loader log buffer declaration")
    source = source.replace(old_buffer, "static char out_buf[10 * 1024 * 1024];")
source, changed = re.subn(r"(?m)^(#define BLOCK_VERSION[ \t]+)3\b", r"\g<1>4", source)
if changed != 1:
    raise ValueError("Expected one version 3 UFS mailbox declaration")

before = """\t\t\t\tif (!EFI_ERROR(s)) {
\t\t\t\t\tbio->flush_blocks(bio);
\t\t\t\t\ts = bio->read_blocks(bio, bio->media->media_id, lba, bytes, block_buffer);"""
after = """\t\t\t\tif (!EFI_ERROR(s)) {
\t\t\t\t\ts = bio->flush_blocks(bio);
\t\t\t\t}
\t\t\t\tif (!EFI_ERROR(s)) {
\t\t\t\t\ts = bio->read_blocks(bio, bio->media->media_id, lba, bytes, block_buffer);"""
if source.count(before) != 1:
    raise ValueError("Expected one write, flush and readback sequence")
Path(sys.argv[2]).write_text(source.replace(before, after))
