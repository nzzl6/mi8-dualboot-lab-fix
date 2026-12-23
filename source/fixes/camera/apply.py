from pathlib import Path
import hashlib
import os
import struct
import sys
src=Path(sys.argv[1])/'bsd/dev/mi8_rproc.c'
text=src.read_text(); here=Path(__file__).parent
native = os.environ.get('MI8_CAMERA_NATIVE', '0') == '1'
mode = 0 if native else 2
seq_path=Path(os.environ.get(f'MI8_CAMERA_MODE{mode}_SEQ',
    here.resolve().parents[2]/'local'/'android-camera-inputs'/f'imx363-semco-mode{mode}.seq'))
if seq_path.is_file():
    raw_seq=seq_path.read_bytes()
    assert len(raw_seq) and len(raw_seq)%8==0
    seq_lines=[]
    half_rate_registers = set()
    for at in range(0,len(raw_seq),8):
        reg,op,pad,value=struct.unpack_from('<HBB I',raw_seq,at)
        assert pad==0
        if native:
            # Dipper Bergamota 3085: half the MIPI output rate, double line length.
            if op == 0 and reg == 0x030b:
                value = 2
                half_rate_registers.add(reg)
            elif op == 0 and reg in (0x0342, 0x0343):
                value = (17664 >> (8 if reg == 0x0342 else 0)) & 0xff
                half_rate_registers.add(reg)
            elif op == 1 and reg == 0x0342:
                value = 17664
                half_rate_registers.update((0x0342, 0x0343))
        seq_lines.append(f'\t{{ 0x{reg:04x}u, {op}u, 0u, 0x{value:x}u }},')
    if native and half_rate_registers != {0x030b, 0x0342, 0x0343}:
        raise ValueError('mode 0 sequence lacks required half-rate registers')
    seq_text=('/* '+seq_path.name+' SHA-256 '+hashlib.sha256(raw_seq).hexdigest()+
        '; local private input, embedded in the injected kernel source. */\n'+'\n'.join(seq_lines))
else:
    if native:
        raise FileNotFoundError(f'native camera mode requires {seq_path}')
    # Keep the build usable without the private Android sequence; stage 5
    # refuses before touching the sensor because the count is below four.
    seq_text='\t{ 0x0112, 0, 0, 0x0a },'
raw_text=(here/'mi8_camera_raw.c.inc').read_text()
if native:
    raw_text = '#define MI8_RAW_NATIVE 1\n' + raw_text
assert raw_text.count('/*__MI8_RAW_SEQ__*/')==1
raw_text=raw_text.replace('/*__MI8_RAW_SEQ__*/',seq_text)
for sensor, marker, default in (
    ('TELE', '/*__MI8_TELE_SEQ__*/', 's5k3m3-mode1.seq'),
    ('FRONT', '/*__MI8_FRONT_SEQ__*/', 's5k3t1-mode1.seq'),
):
    path = Path(os.environ.get(f'MI8_CAMERA_{sensor}_SEQ', here.resolve().parents[2]/'local'/'android-camera-inputs'/default))
    lines = []
    if path.is_file():
        blob = path.read_bytes()
        assert len(blob) > 24 and len(blob) % 8 == 0
        for reg, op, pad, value in struct.iter_unpack('<HBBI', blob):
            assert pad == 0 and op in (0, 1, 2)
            lines.append(f'\t{{ 0x{reg:04x}u, {op}u, 0u, 0x{value:x}u }},')
        lines.insert(0, f'/* {path.name} SHA-256 {hashlib.sha256(blob).hexdigest()} */')
    else:
        lines.append('\t{ 0x0112, 0, 0, 0x0a },')
    assert raw_text.count(marker) == 1
    raw_text = raw_text.replace(marker, '\n'.join(lines))
anchor='/* Called while the system starts (bsd/dev/redwood_input.c). */'
assert text.count(anchor)==1
text=text.replace(anchor,(here/'mi8_camera_tpg.c.inc').read_text()+'\n'+
                   (here/'mi8_camera_probe.c.inc').read_text()+'\n'+raw_text+'\n'+anchor)
anchor='\tRedwoodOLYHALStart();'
assert text.count(anchor)==1
extra=r"""
	uint32_t camera_stage = 0;
	if (PE_parse_boot_argn("mi8_camera_stage", &camera_stage, sizeof(camera_stage))) {
		say("mi8cam: staged protocol 1 requested stage=%u\n", camera_stage);
		(void)PE_parse_boot_argn("mi8_camera_start_delay_ms", &mi8_cam_start_delay_ms, sizeof(mi8_cam_start_delay_ms));
		(void)PE_parse_boot_argn("mi8_camera_checkpoint_ms", &mi8_cam_checkpoint_ms, sizeof(mi8_cam_checkpoint_ms));
		if (mi8_cam_start_delay_ms > 60000 || mi8_cam_checkpoint_ms > 2000) {
			say("mi8cam: stage=%u end result=%d\n", camera_stage, EINVAL);
			return;
		}
		if (camera_stage <= 7) {
			thread_t thread;
			if (kernel_thread_start(mi8_camera_staged_thread, (void *)(uintptr_t)camera_stage, &thread) == KERN_SUCCESS)
				thread_deallocate(thread);
			else say("mi8cam: stage=%u end result=%d\n", camera_stage, EAGAIN);
		} else say("mi8cam: stage=%u end result=%d\n", camera_stage, ENOTSUP);
		/* Stage 7 publishes the camera device alongside MSS, audio and motion. */
		if (camera_stage != 7) return;
	}
"""
text=text.replace(anchor,anchor+extra,1)
src.write_text(text)

