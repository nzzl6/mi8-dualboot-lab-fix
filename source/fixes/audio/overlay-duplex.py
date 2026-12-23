from pathlib import Path
import sys
root=Path(sys.argv[1])
def sub(s,a,b):
    assert s.count(a)==1,(a,s.count(a))
    return s.replace(a,b,1)
p=root/'bsd/dev/mi8_audio_smmu.h';s=p.read_text()
s=sub(s,'uint64_t table_phys[5], pages[8];','uint64_t table_phys[5], pages[16];\n\tunsigned page_count;')
s=sub(s,'struct mi8_smmu_mapping *mi8_audio_smmu_begin(void);','struct mi8_smmu_mapping *mi8_audio_smmu_begin(void);\nstruct mi8_smmu_mapping *mi8_audio_smmu_shared(void);')
p.write_text(s)
p=root/'bsd/dev/mi8_audio_smmu.c';s=p.read_text()
anchor='static bool\nas_walk_pages('
s=sub(s,anchor,'''static unsigned
as_memory_pages(const struct mi8_smmu_memory *m)
{
    return m->page_count ? m->page_count : 8;
}

'''+anchor)
s=sub(s,'for (unsigned n = 0; n <= 8; n++) {','for (unsigned n = 0; n <= as_memory_pages(m); n++) {')
s=sub(s,'if (n == 8 ? walk != 0','if (n == as_memory_pages(m) ? walk != 0')
s=sub(s,'if (!root || !m->buffer) return false;','if (!root || !m->buffer || (as_memory_pages(m) != 8 && as_memory_pages(m) != 16)) return false;')
s=s.replace('n < m->table_count + 8','n < m->table_count + as_memory_pages(m)')
s=s.replace('n < 8; n++) l3[','n < as_memory_pages(m); n++) l3[')
s=s.replace('n < 8; n++) alias_l3[','n < as_memory_pages(m); n++) alias_l3[')
s=sub(s,'\t(void)ctx;\n\tif (kmem_alloc(kernel_map, &tables,','''    (void)ctx;
    uint32_t duplex=0;
    PE_parse_boot_argn("mi8_av_duplex",&duplex,sizeof(duplex));
    m->page_count=duplex==1 ? 16 : 8;
\tif (kmem_alloc(kernel_map, &tables,''')
s=s.replace('&buffer, 32768,','&buffer, as_memory_pages(m)*4096,')
s=s.replace('n < 8; n++) m->pages[n]','n < as_memory_pages(m); n++) m->pages[n]')
s=s.replace('(vm_offset_t)m->buffer + 32768','(vm_offset_t)m->buffer + as_memory_pages(m)*4096')
s=s.replace('(vm_offset_t)m->buffer, 32768','(vm_offset_t)m->buffer, as_memory_pages(m)*4096')
s=sub(s,'static struct mi8_smmu_mapping native_play_map;','''static struct mi8_smmu_mapping native_play_map;
struct mi8_smmu_mapping *
mi8_audio_smmu_shared(void)
{
    return native_play_map.active && native_play_map.mem.page_count==16 ?
        &native_play_map : NULL;
}''')
s=sub(s,'\tif (!native_play_map.active || offset > 32768 || bytes > 32768 - offset) return;','''    size_t capacity=as_memory_pages(&native_play_map.mem)*4096;
    if (!native_play_map.active || offset>capacity || bytes>capacity-offset) return;''')
s=s.replace('software walk: low/SID aliases each 8 pages correct; both ninth pages invalid; no DMA proof','software walk: low/SID aliases checked with unmapped guard page; no DMA proof')
p.write_text(s)

p=root/'bsd/dev/mi8_audio.c';s=p.read_text()
api='''#ifndef MI8_GLINK_HOST_TEST
#include <pexpert/pexpert.h>
extern bool mi8_duplex_start(struct mi8_glink *,const struct mi8_glink_cfg *);
extern bool mi8_duplex_stop(bool);
extern bool mi8_duplex_receive(const void *,size_t);
static bool duplex_enabled;
#endif

'''
anchor='static void\nreceive(void *ctx, const void *packet, size_t length)\n{'
s=sub(s,anchor,api+anchor+'''
#ifndef MI8_GLINK_HOST_TEST
    if (duplex_enabled && mi8_duplex_receive(packet,length)) return;
#endif''')
anchor='\ttransport.raw.receive = receive; transport.raw.ctx = session;'
s=sub(s,anchor,anchor+'''
#ifndef MI8_GLINK_HOST_TEST
    uint32_t duplex=0;
    PE_parse_boot_argn("mi8_av_duplex",&duplex,sizeof(duplex));
    duplex_enabled=play && duplex==1;
    if (duplex_enabled) {
        transport.auxiliary=transport.raw;
        memset(&transport.raw,0,sizeof(transport.raw));
    }
#endif''')
anchor='\tmemcpy(memory->pages,map->mem.pages,sizeof(memory->pages)); memory->slot=map->slot;memory->bank=map->bank;'
s=sub(s,anchor,anchor+'''
    if (duplex_enabled && !mi8_duplex_start(s->link,s->io)) {
        TELL((*s),"mi8rp: microphone worker did not start\\n");
        (void)mi8_rproc_audio_smmu_end(true);
        return false;
    }''')
s=sub(s,'mi8_rproc_audio_smmu_end(safe)','mi8_rproc_audio_smmu_end(safe && mi8_duplex_stop(false))')
anchor='mi8_audio_finish_play(bool pas_shutdown)\n{'
s=sub(s,anchor,anchor+'''
#ifndef MI8_GLINK_HOST_TEST
    if (duplex_enabled && !mi8_duplex_stop(pas_shutdown)) return false;
#endif''')
anchor='\tuint32_t close_ms=1000;'
s=sub(s,anchor,'''#ifndef MI8_GLINK_HOST_TEST
    if (play && duplex_enabled && !mi8_duplex_stop(false))
        play_pcm.result.deferred=true;
#endif
'''+anchor)
p.write_text(s)
p=root/'bsd/dev/mi8_rproc.c';s=p.read_text()
start=s.index('void\nmi8_rproc_init(void)')
anchor='\tPE_parse_boot_argn("mi8rp_pause", &pause_ms, sizeof(pause_ms));'
assert s[start:].count(anchor)==2
insert='''    uint32_t av_duplex=0;
    PE_parse_boot_argn("mi8_av_duplex",&av_duplex,sizeof(av_duplex));
    if (av_duplex==1 && audio_session_stream)
        (void)redwood_mic_pcm_publish();
'''
s=s[:start]+s[start:].replace(anchor,insert+anchor,1)
p.write_text(s)
p=root/'bsd/dev/mi8_audio_smmu.c'
s=p.read_text()
p.write_text('#ifndef MI8_SMMU_HOST_TEST\n#include <pexpert/pexpert.h>\n#endif\n'+s)
p=root/'bsd/dev/mi8_audio_smmu.c';s=p.read_text()
s=sub(s,'for (unsigned n = 0; n <= as_memory_pages(m); n++) {',
'''unsigned span=as_memory_pages(m)==16 ? 24 : 8;
    for (unsigned n = 0; n <= span; n++) {''')
s=sub(s,'if (n == as_memory_pages(m) ? walk != 0 : walk != 1 || phys != m->pages[n] || attrs != MI8_AS_PTE) return false;',
'''bool guard=n==span || (span==24 && n>=8 && n<16);
        unsigned physical_page=n<8 ? n : n-8;
        if (guard ? walk!=0 : walk!=1 || phys!=m->pages[physical_page] || attrs!=MI8_AS_PTE) return false;''')
s=s.replace('((MI8_AS_IOVA >> 12) & 511) + n] = m->pages[n]',
'''((MI8_AS_IOVA >> 12) & 511) + n +
        (as_memory_pages(m)==16 && n>=8 ? 8 : 0)] = m->pages[n]''')
p.write_text(s)