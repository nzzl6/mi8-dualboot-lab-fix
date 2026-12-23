from pathlib import Path
import sys
src = Path(sys.argv[1])
path = src / 'bsd/dev/mi8_rproc.c'
text = path.read_text()
anchor = '\tPE_parse_boot_argn("mi8rp_pause", &pause_ms, sizeof(pause_ms));'
start = text.index('void\nmi8_rproc_init(void)')
assert text[start:].count(anchor) == 2
extra = '''\t/* Input DMA uses the same audio route as playback. Reserve it before
\t * the radio worker chooses a stream-match slot or context bank. */
\tuint32_t mic_capture = 0;
\tPE_parse_boot_argn("mi8_mic_probe", &mic_capture, sizeof(mic_capture));
\tif (mic_capture == 1 && shared_step == 9 && audio == 0) {
\t\tadsp_shared_serial = true;
\t\taudio_smmu_serial = true;
\t\t__atomic_store_n(&audio_route_owner, 1, __ATOMIC_RELEASE);
\t\tsay("mi8rp: capture reserves SMMU slot 8 / bank 43 before Wi-Fi\\n");
\t}
'''
path.write_text(text[:start] + text[start:].replace(anchor, extra + anchor, 1))
path = src / 'bsd/dev/redwood_mic.c'
text = path.read_text()
anchor = '\t__atomic_store_n(&ios_wants, 1, __ATOMIC_RELEASE);\n\treturn 0;'
assert text.count(anchor) == 1
text = text.replace(anchor, '''\tring_read = __atomic_load_n(&ring_written, __ATOMIC_ACQUIRE);
\tring_primed = false;
\tring_skipped = ring_dry = 0;
''' + anchor, 1)
path.write_text(text)