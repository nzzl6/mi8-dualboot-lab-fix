from pathlib import Path
import subprocess,shlex,sys,os,re
out=Path.cwd()
h=Path(os.environ['H'])
build=h/'xnu-deps/build/mesa/build-softpipe-freedreno'
air=build.parent/'mesa-25.0.7/src/compiler/air/air_metal.c'
metal=h/'userland/src/redwoodmetal.m'
def one(s,a,b):
 assert s.count(a)==1,(a,s.count(a))
 return s.replace(a,b)
extra=r"""
__attribute__((visibility("default")))
int mi8_clear_color(struct rwa_texture *t, const float rgba[4], char *why, size_t why_size);
int mi8_clear_color(struct rwa_texture *t, const float rgba[4], char *why, size_t why_size)
{
   if (!t || !t->res || !t->device || !t->device->pipe ||
       !(t->res->bind & PIPE_BIND_RENDER_TARGET) || t->res->target != PIPE_TEXTURE_2D ||
       format_is_depth_stencil(t->res->format)) return -1;
   struct pipe_context *p = t->device->pipe;
   struct pipe_surface *surface = p->create_surface(p,t->res,
      &(struct pipe_surface){.format=t->res->format});
   if (!surface) return -2;
   struct pipe_framebuffer_state fb = {.width=t->res->width0, .height=t->res->height0,
       .nr_cbufs=1, .samples=MAX2(1,t->res->nr_samples), .cbufs={surface}};
   union pipe_color_union color = {0};
   memcpy(color.f,rgba,sizeof(color.f));
   p->set_framebuffer_state(p,&fb);
   p->clear(p,PIPE_CLEAR_COLOR0,NULL,&color,0.0,0);
   /* Keep the framebuffer and surface alive until the queued clear completes,
    * following the existing rwa_render_draw submission and cleanup order. */
   int rc = finish_or_say_why(t->device, true, "clear", why, why_size);
   p->set_framebuffer_state(p,&(struct pipe_framebuffer_state){0});
   p->surface_destroy(p,surface);
   return rc;
}

__attribute__((visibility("default")))
int mi8_resolve(struct rwa_texture *src, struct rwa_texture *dst);
int mi8_resolve(struct rwa_texture *src, struct rwa_texture *dst)
{
   MI8_LOCK_CONTEXT();
   if (!src || !dst || !src->res || !dst->res || src->device != dst->device)
      return -1;
   struct pipe_resource *a = src->res, *b = dst->res;
   if (a->nr_samples <= 1 || b->nr_samples > 1 || a->format != b->format ||
       a->target != PIPE_TEXTURE_2D || b->target != PIPE_TEXTURE_2D ||
       a->width0 != b->width0 || a->height0 != b->height0)
      return -2;
   struct pipe_box box = {.width=a->width0, .height=a->height0, .depth=1};
   struct pipe_blit_info blit = {
      .src = {.resource=a, .format=a->format, .box=box},
      .dst = {.resource=b, .format=b->format, .box=box},
      .filter=PIPE_TEX_FILTER_NEAREST, .mask=PIPE_MASK_RGBA
   };
   struct pipe_context *pipe = src->device->pipe;
   pipe->blit(pipe, &blit);
   char why[512];
   return finish_or_say_why(src->device, true, "resolve", why, sizeof(why));
}
"""
# Freedreno dereferences zsbuf whenever a depth or stencil test is enabled.
# A color-only pass uses the pipeline's disabled state even if the encoder
# carries a depth/stencil state from an earlier draw.
source = one(air.read_text(), 'draw->depth_stencil ? draw->depth_stencil->cso',
             'fb.zsbuf && draw->depth_stencil ? draw->depth_stencil->cso')
# One Gallium context is shared by all Metal queues on this device. A flush
# on another thread can invalidate ctx->batch midway through fd6_draw_vbos.
# Public calls can nest (e.g. dispatch_buffers calls dispatch).
guard = r"""
#include <pthread.h>
static pthread_mutex_t mi8_context = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
static void mi8_unlock(pthread_mutex_t **lock)
{
   pthread_mutex_unlock(*lock);
}
#define MI8_LOCK_CONTEXT() \
   pthread_mutex_t *guard __attribute__((cleanup(mi8_unlock))) = &mi8_context; \
   pthread_mutex_lock(guard)
"""
entries = re.compile(r'^(?:rwa_\w+|int mi8_clear_color)\([^;{}]*\)\n\{', re.M)
# Chlorophyll's A630 blitter requires matching storage and raster sample counts.
source = one(source, '.nr_samples = query_samples,',
             '.nr_samples = query_samples, .nr_storage_samples = query_samples,')
locked, count = entries.subn(lambda match: match.group() + '\n   MI8_LOCK_CONTEXT();', source + extra)
assert count == 32, count
(out/'air_metal.c').write_text(guard + locked)
target='src/gallium/drivers/freedreno/libredwoodair.dylib'
cmds=subprocess.check_output(['ninja','-t','commands',target],cwd=build,text=True).splitlines()
cc,=[shlex.split(x) for x in cmds if x.endswith('/air_metal.c')]
obj=cc[cc.index('-o')+1]
cc=cc[:cc.index('-MD')]+['-I'+str(air.parent),'-c',str(out/'air_metal.c'),'-o',str(out/'air.o')]
link=shlex.split(cmds[-1])
assert link.count(obj)==1 and link[link.index('-o')+1]==target
link[link.index(obj)]=str(out/'air.o')
link[link.index('-o')+1]=str(out/'libredwoodair.dylib')
for name,cmd in [('compile',cc),('link',link)]:
 (out/(name+'.txt')).write_text(shlex.join(cmd))
 subprocess.run(cmd,cwd=build,check=True)
s=metal.read_text()
s=one(s,'@interface RedwoodMetalWork : NSObject {','@interface RedwoodMetalWork : NSObject {\n@public id mi8ClearTarget;')
s=one(s,'@implementation RedwoodMetalWork\n@end','@implementation RedwoodMetalWork\n- (void)dealloc { [mi8ClearTarget release]; [super dealloc]; }\n@end')
s=one(s,'if (work->render != nil) {',r'''if (work->mi8ClearTarget) {
            int (*clear)(struct rwa_texture *,const float *,char *,size_t) =
                (int (*)(struct rwa_texture *,const float *,char *,size_t))dlsym(mesa.handle,"mi8_clear_color");
            int result = clear ? clear([work->mi8ClearTarget mesaTexture],work->clearColor,why,sizeof(why)) : -3;
            if (result) {
                rw_print("mi8 clear failed %d: %s\n", result, why);
                _error = [[NSError errorWithDomain:@"RedwoodMetal" code:3 userInfo:nil] retain];
                _status = RW_CB_ERROR;
                goto done;
            }
            continue;
        }
        if (work->render != nil) {''')
s=one(s,'BOOL _clears;', 'BOOL _clears, _mi8SimpleClear;')
s=one(s,'_clears = YES;', '''_clears = YES;
            _mi8SimpleClear = [attachment level]==0 && [attachment slice]==0 &&
                [attachment depthPlane]==0 && [attachment storeAction]==MTLStoreActionStore;''')
s=one(s,'work->clears = _clears;', 'work->clears = _clears;\n    _clears = NO;')
i=s.index('- (void)endEncoding\n{\n\t[super endEncoding];',s.index('BOOL _clears,'))
j=s.index('[super endEncoding];',i)
s=s[:j]+'''if (_clears && _mi8SimpleClear && _colorCount==1 && _color[0] &&
            !_clearsDepth && !_clearsStencil) {
        RedwoodMetalWork *work=[[RedwoodMetalWork alloc] init];
        work->mi8ClearTarget=[_color[0] retain];
        memcpy(work->clearColor,_clearColor,sizeof(_clearColor));
        [_commandBuffer recordWork:work];
        [work release];
        _clears=NO;
    }
    '''+s[j:]
s=one(s,'@public id mi8ClearTarget;', '@public id mi8ClearTarget, mi8ResolveTarget;')
s=one(s,'[mi8ClearTarget release];','[mi8ClearTarget release]; [mi8ResolveTarget release];')
s=one(s,'if (work->mi8ClearTarget) {',r'''if (work->mi8ResolveTarget) {
            typedef int (*Resolve)(struct rwa_texture *, struct rwa_texture *);
            Resolve resolve = (Resolve)dlsym(mesa.handle, "mi8_resolve");
            if (!resolve || resolve([work->mi8ClearTarget mesaTexture],
                                    [work->mi8ResolveTarget mesaTexture])) {
                _error = [[NSError errorWithDomain:@"RedwoodMetal" code:4 userInfo:nil] retain];
                _status = RW_CB_ERROR;
                goto done;
            }
            continue;
        }
        if (work->mi8ClearTarget) {''')
s=one(s,'id _color[8];','id _color[8], _mi8Resolve[8];')
start=s.index('/*\n\t\t * A resolve is the one thing')
end=s.index('if (i == 0 && [attachment loadAction]',start)
s=s[:start]+'''NSUInteger store = [attachment storeAction];
        if ((store == MTLStoreActionMultisampleResolve ||
             store == MTLStoreActionStoreAndMultisampleResolve) &&
            ![attachment level] && ![attachment slice] && ![attachment depthPlane] &&
            ![attachment resolveLevel] && ![attachment resolveSlice] &&
            ![attachment resolveDepthPlane]) {
            _mi8Resolve[i] = [attachment resolveTexture];
        }
        '''+s[end:]
s=one(s,'[attachment storeAction]==MTLStoreActionStore;',
      '(store == MTLStoreActionStore || _mi8Resolve[i]);')
s=one(s,'_clears=NO;\n    }','''_clears=NO;
    }
    for (unsigned i=0; i<_colorCount; ++i) {
        if (!_mi8Resolve[i]) continue;
        RedwoodMetalWork *resolve = [[RedwoodMetalWork alloc] init];
        resolve->mi8ClearTarget = [_color[i] retain];
        resolve->mi8ResolveTarget = [_mi8Resolve[i] retain];
        [_commandBuffer recordWork:resolve];
        [resolve release];
    }''')
(out/'redwoodmetal.m').write_text(s)

