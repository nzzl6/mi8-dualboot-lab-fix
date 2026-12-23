from pathlib import Path
import sys

root, out = map(Path, sys.argv[1:])
def sub(s, a, b):
    assert s.count(a) == 1, (a, s.count(a))
    return s.replace(a,b,1)

p = root/'bsd/dev/redwood_mic.c'
s = p.read_text()
s = sub(s,'\tios_wants = 1;\n\treturn 0;', '\t__atomic_store_n(&ios_wants, 1, __ATOMIC_RELEASE);\n\treturn 0;')
s = sub(s,'\tios_wants = 0;\n\treturn 0;', '\t__atomic_store_n(&ios_wants, 0, __ATOMIC_RELEASE);\n\treturn 0;')
i=s.index('/* ---- listening ')
s = s[:i] + r'''int redwood_mic_pcm_publish(void);
bool redwood_mic_pcm_wants(void);
bool redwood_mic_pcm_stopping(void);
void redwood_mic_pcm_shutdown(void);
void redwood_mic_pcm_write(const int16_t *, unsigned);

int
redwood_mic_pcm_publish(void)
{
	if (ring) return EALREADY;
	ring = kalloc_data(RING_FRAMES * sizeof(int16_t), Z_WAITOK | Z_ZERO);
	if (!ring) return ENOMEM;
	int major = cdevsw_add(-1, &mic_cdevsw);
	if (major < 0 || !devfs_make_node(makedev(major, 0), DEVFS_CHAR,
	    UID_ROOT, GID_WHEEL, 0666, "redwood-mic")) {
		kfree_data(ring, RING_FRAMES * sizeof(int16_t));
		ring = NULL;
		return ENXIO;
	}
	return 0;
}

bool
redwood_mic_pcm_wants(void)
{
	return __atomic_load_n(&ios_wants, __ATOMIC_ACQUIRE) != 0;
}

bool
redwood_mic_pcm_stopping(void)
{
	return __atomic_load_n(&stopping, __ATOMIC_ACQUIRE);
}

void
redwood_mic_pcm_shutdown(void)
{
	__atomic_store_n(&stopping, true, __ATOMIC_RELEASE);
}

void
redwood_mic_pcm_write(const int16_t *pcm, unsigned frames)
{
	if (ring && redwood_mic_pcm_wants() && !redwood_mic_pcm_stopping()) ring_put(pcm, frames);
}

''' + s[i:]
p.write_text(s)

p=root/'bsd/dev/mi8_rproc.c'
s=p.read_text()
pos=s.index('\t\tif (last >= 13)', s.index('\t\t\t/* The established step8 failure behavior'))
s=s[:pos]+r'''		if (__atomic_load_n(&cap_running, __ATOMIC_ACQUIRE)) {
			if (cap_dma_retained && down) {
				cap_dma_retained = !mi8_rproc_audio_smmu_end(true);
			}
			__atomic_store_n(&cap_running, false, __ATOMIC_RELEASE);
		}
'''+s[pos:]
s=sub(s,'\tpause_ms = 0;\n\trproc_stop_audio();',r'''	pause_ms = 0;
	redwood_mic_pcm_shutdown();
	uint64_t deadline = now_us() + 4500000;
	while (__atomic_load_n(&cap_running, __ATOMIC_ACQUIRE) && now_us() < deadline) {
		delay_for_interval(10, NSEC_PER_MSEC);
	}
	rproc_stop_audio();''')
s=sub(s,'\t\treturn adsp_slimbus_probe(&cfg);',r'''		__atomic_store_n(&cap_running, true, __ATOMIC_RELEASE);
		return adsp_slimbus_probe(&cfg);''')
p.write_text(s)
