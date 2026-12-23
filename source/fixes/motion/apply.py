from pathlib import Path
import sys
def get(name):
    p=Path(sys.argv[1])/name
    return p,p.read_text()
def replace(text, old, new):
    assert text.count(old)==1, (old,text.count(old))
    return text.replace(old,new,1)
file, text = get('bsd/dev/mi8_hostsvc.h')
text = replace(text, '#include <stddef.h>', '#include <stdbool.h>\n#include <stddef.h>')
text = replace(text, '\tvoid *ctx;\n};', '\tvoid *ctx;\n\tbool pdm_only;\n};')
file.write_text(text)

file, text = get('bsd/dev/mi8_hostsvc.c')
text = replace(text, '    !cfg->part_size', '    (!cfg->pdm_only && (!cfg->part_size')
text = replace(text, '!cfg->rmtfs_size || cfg->rmtfs_phys > UINT64_MAX - cfg->rmtfs_size ||',
    '!cfg->rmtfs_size || cfg->rmtfs_phys > UINT64_MAX - cfg->rmtfs_size)) ||')
for suffix in ['\n\t\th->endpoints[i].port = h->cfg.qrtr->open', '\n\t\terror = h->cfg.publish']:
    text = replace(text, 'for (i = 0; i < 3; i++) {' + suffix,
        'for (i = h->cfg.pdm_only ? 2 : 0; i < 3; i++) {' + suffix)
file.write_text(text)

file,text=get('bsd/dev/mi8_rproc.c')
hook='/* Called while the system starts (bsd/dev/redwood_input.c). */'
probe=(Path(__file__).parent/'probe.c.inc').read_text()
text=replace(text,hook,probe+'\n'+hook)
anchor='\tPE_parse_boot_argn("mi8rp_pause", &pause_ms, sizeof(pause_ms));'
head,tail=text.split("\nmi8_rproc_init(void)",1)
tail=tail.replace(anchor,''' uint32_t compass=0;
 if (PE_parse_boot_argn("mi8_ssc_compass_probe",&compass,sizeof(compass)) &&
     compass==1 && mi8_motion_device_init()) {
  thread_t worker;
  adsp_shared_serial=true;
  mi8_motion_reset();
  __atomic_store_n(&mi8_slpi_worker_live, true, __ATOMIC_RELEASE);
  if (kernel_thread_start(mi8_ssc_compass_probe,NULL,&worker)==KERN_SUCCESS) {
   thread_deallocate(worker);
  } else {
   __atomic_store_n(&mi8_slpi_worker_live, false, __ATOMIC_RELEASE);
  }
 }
'''+anchor,1)
text=head+"\nmi8_rproc_init(void)"+tail
text=replace(text,'static bool\nfs_mount(void)','static bool\nfs_mount_locked(void)')
anchor='static uint32_t\nfs_next(uint32_t cluster)'
text=replace(text,anchor,'''static LCK_GRP_DECLARE(mi8_modem_fs_group, "mi8-modem-fs");
static LCK_MTX_DECLARE(mi8_modem_fs_lock, &mi8_modem_fs_group);

static bool
fs_mount(void)
{
 lck_mtx_lock(&mi8_modem_fs_lock);
 bool ok=fs_mount_locked();
 lck_mtx_unlock(&mi8_modem_fs_lock);
 return ok;
}

'''+anchor)
anchor='\tpause_ms = 0;'
i=text.index(anchor,text.index('mi8_rproc_stop(void)'))
text=text[:i]+''' __atomic_store_n(&mi8_slpi_stop_requested,true,__ATOMIC_RELEASE);
 uint64_t sensor_stop_deadline=now_us()+3500000;
 while (__atomic_load_n(&mi8_slpi_worker_live,__ATOMIC_ACQUIRE) &&
        now_us()<sensor_stop_deadline) {
  delay_for_interval(10,NSEC_PER_MSEC);
 }
'''+text[i:]
file.write_text(text)
