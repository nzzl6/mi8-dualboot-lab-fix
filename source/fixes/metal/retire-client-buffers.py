"""Retire in-flight GPU buffers after their owner closes without a global fence wait."""
from pathlib import Path
import sys

path = Path(sys.argv[1])
source = path.read_text()


def replace(old, new):
    global source
    if source.count(old) != 1:
        raise ValueError(f"Unexpected RedwoodGPU anchor: {old}")
    source = source.replace(old, new)


replace('#define GPU_LEFT                64', '''#define GPU_LEFT                64

/* A client may close while other clients are still submitting. Keep the
 * closing client's in-flight buffers alive outside the IOUserClient until
 * its own fence completes. All operations use gGPULock. */
struct gpu_retired {
    struct gpu_left left;
    struct gpu_retired *next;
};
static struct gpu_retired *gGPURetired;

static bool
retireClientBuffer(const struct gpu_left *left)
{
    struct gpu_retired *retired = IONewZero(struct gpu_retired, 1);
    if (retired == NULL) return false;
    retired->left = *left;
    retired->next = gGPURetired;
    gGPURetired = retired;
    return true;
}

static void
reapRetiredClientBuffers(void)
{
    struct gpu_retired **link = &gGPURetired;
    while (*link != NULL) {
        struct gpu_retired *retired = *link;
        struct gpu_left *left = &retired->left;
        if (!redwood_gpu_ready() || !redwood_gpu_done(left->fence)) {
            link = &retired->next;
            continue;
        }
        redwood_gpu_unmap(left->address, left->size);
        redwood_gpu_address_free(left->address, left->size);
        if (left->memory != NULL) left->memory->release();
        if (left->surface != NULL) MiniIOSurfaceDrop(left->surface);
        *link = retired->next;
        IODelete(retired, struct gpu_retired, 1);
    }
}''')
replace('\tuint32_t                fSubmits;', '''\tuint32_t                fSubmits;
\tuint32_t                fLastFence;
\tbool                    fClosing;''')
replace('\tif (busy && fLeftCount == GPU_LEFT) {', '''\tif (busy && fClosing) {
\t\tstruct gpu_left left = {b->memory, b->surface, b->address, b->size, b->fence, b->flags};
\t\tif (retireClientBuffer(&left)) {
\t\t\tb->memory = NULL;
\t\t\tb->surface = NULL;
\t\t\tfBufferCount--;
\t\t\tfBufferBytes -= b->size;
\t\t\treturn;
\t\t}
\t}
\tif (busy && !fClosing && fLeftCount == GPU_LEFT) {''')
replace('RedwoodGPUUserClient::reap(void)\n{', '''RedwoodGPUUserClient::reap(void)
{
\treapRetiredClientBuffers();''')
replace('''\t\t/* what the client had the GPU do last may still be going on, in these buffers */
\t\tif (redwood_gpu_ready()) {
\t\t\tgpuWait(redwood_gpu_last(), 1000);
\t\t}''', '''\t\t/* Closing a client must not mark every other client's queued work as hung.
\t\t * A short wait for this client's own fence is optional; otherwise
\t\t * retain in-flight buffers for asynchronous retirement. */
\t\tfClosing = true;
\t\tif (redwood_gpu_ready() && fLastFence != 0) {
\t\t\tgpuWait(fLastFence, 250);
\t\t}''')
replace('''\t\tif (fLeftCount != 0) {
\t\t\tIOLog("RedwoodGPU: the GPU is not done with %u buffers of a program that is gone: they stay its own\\n", fLeftCount);
\t\t}''', '''\t\tuint32_t deferred = 0, retained = 0;
\t\tfor (uint32_t i = 0; i < fLeftCount; ++i) {
\t\t\tif (retireClientBuffer(&fLeft[i])) deferred++;
\t\t\telse retained++;
\t\t}
\t\tfLeftCount = 0;
\t\tif (deferred || retained) {
\t\t\tIOLog("RedwoodGPU: closing client fence %u; %u buffers deferred, %u retained\\n",
\t\t\t    fLastFence, deferred, retained);
\t\t}''')
replace('\tprofile.next(PS_OTHER);\n\tif (gpu_log && request->fence != 0) {',
        '\tif (request->fence != 0) fLastFence = request->fence;\n'
        '\tprofile.next(PS_OTHER);\n\tif (gpu_log && request->fence != 0) {')
replace('''		    (uint64_t) cmds[i].submit_offset + cmds[i].size > b->size) {''',
        '''		    cmds[i].size == 0 || cmds[i].size / 4 > 0x000fffffu ||
		    (uint64_t) cmds[i].submit_offset + cmds[i].size > b->size) {''')
replace('''	profile.next(PS_RING);
	request->fence = redwood_gpu_submit(addresses, words, count);''',
        '''	{
		uint64_t total_ib_words = 0;
		for (uint32_t i = 0; i < count; ++i) total_ib_words += words[i];
		if (count > 1 && total_ib_words > 0x000fffffu) {
			static uint32_t split_said;
			if (++split_said <= 16 || (split_said & 63) == 0)
				IOLog("RedwoodGPU: oversized submission split into %u IBs, %llu words\\n",
				    count, total_ib_words);
		}
	}
	profile.next(PS_RING);
	request->fence = redwood_gpu_submit(addresses, words, count);''')
path.write_text(source)
