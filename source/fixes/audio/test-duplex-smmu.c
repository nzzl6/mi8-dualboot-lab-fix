#define main legacy_smmu_main
#include "mi8-audio-smmu.c"
#undef main
static bool capture_allocate(void *ctx,struct mi8_smmu_memory *mem)
{
    if (!allocate(ctx,mem)) return false;
    mem->page_count=16;
    for(unsigned n=8;n<16;n++) mem->pages[n]=0xa0000000ull+n*0x2000;
    ((struct model *)ctx)->memory=*mem;
    return true;
}
static bool duplicate_allocate(void *ctx,struct mi8_smmu_memory *mem)
{
    if(!capture_allocate(ctx,mem)) return false;
    mem->pages[8]=mem->pages[0];
    ((struct model *)ctx)->memory=*mem;
    return true;
}
int main(void)
{
    for(unsigned duplicate=0;duplicate<2;duplicate++){
        struct model *m=fresh();
        struct mi8_smmu_mapping map;
        struct mi8_smmu_result result;
        const struct mi8_smmu_ops ops={
            m,read_reg,write_reg,wait_us,log_line,
            duplicate?duplicate_allocate:capture_allocate,
            release,cache,table_read,&m->claim
        };
        bool began=mi8_smmu_begin(&ops,&map,&result,true);
        if(duplicate){
            CHECK(!began && !m->writes && m->releases==1);
        }else{
            CHECK(began && map.mem.page_count==16);
            for(unsigned form=0;form<2;form++)for(unsigned n=0;n<=24;n++){
                uint64_t pa=0,attrs=0;
                int walk=mi8_smmu_walk(table_read,m,map.mem.table_phys[0],
                    MI8_AS_IOVA+(form?(1ull<<32):0)+4096*n,&pa,&attrs);
                bool guard=n==24 || (n>=8 && n<16);
                unsigned index=n<8 ? n : n-8;
                CHECK(guard?walk==0:walk==1 && pa==map.mem.pages[index] && attrs==MI8_AS_PTE);
            }
            CHECK(mi8_smmu_end(&map,true) && m->releases==1);
        }
        free(m);
    }
    printf("DUPLEX SMMU PASS %u checks\n",checks);
    return 0;
}
