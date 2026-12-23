
/*
 * A single GLINK edge carries QRTR plus APR. Responses for capture tokens
 * are queued, then parsed only by the capture thread. The playback thread
 * never mutates capture's pending transaction or QMI state.
 */
extern boolean_t thread_is_active(thread_t);
static struct mi8_glink *duplex_link;
static struct mi8_glink_cfg duplex_cfg;
static void *duplex_reply_context;
static bool duplex_running,duplex_stop_requested;
static thread_t duplex_thread;
static LCK_MTX_DECLARE(duplex_queue_lock, &wsmmu_lock_group);
struct duplex_packet {
    void *context;
    uint32_t node,port;
    size_t length;
    bool qmi;
    uint8_t data[512];
};
static struct duplex_packet duplex_packets[32];
static unsigned duplex_head,duplex_tail;
static void slim_receive_impl(void *,uint32_t,uint32_t,const void *,size_t);
static void slim_apr_reply(void *,const void *,size_t);
static void
duplex_enqueue(bool qmi,void *ctx,uint32_t node,uint32_t port,const void *data,size_t length)
{
    lck_mtx_lock(&duplex_queue_lock);
    if (length<=512 && duplex_head-duplex_tail<32) {
        struct duplex_packet *p=&duplex_packets[duplex_head%32];
        p->context=ctx;p->node=node;p->port=port;p->length=length;p->qmi=qmi;
        memcpy(p->data,data,length);
        duplex_head++;
    }
    lck_mtx_unlock(&duplex_queue_lock);
}
static void
slim_receive(void *ctx,uint32_t node,uint32_t port,const void *data,size_t length)
{
    duplex_enqueue(true,ctx,node,port,data,length);
}
bool
mi8_duplex_receive(const void *packet,size_t length)
{
    const uint8_t *p=packet;
    if (length<20 || p[15]!=0x20) return false;
    duplex_enqueue(false,NULL,0,0,packet,length);
    return true;
}
static void
capture_poll(struct mi8_glink *link)
{
    mi8_glink_poll_once(link);
    for (;;) {
        struct duplex_packet packet;
        lck_mtx_lock(&duplex_queue_lock);
        if (duplex_tail==duplex_head) {
            lck_mtx_unlock(&duplex_queue_lock);
            break;
        }
        packet=duplex_packets[duplex_tail++%32];
        lck_mtx_unlock(&duplex_queue_lock);
        if (packet.qmi)
            slim_receive_impl(packet.context,packet.node,packet.port,packet.data,packet.length);
        else if (duplex_reply_context)
            slim_apr_reply(duplex_reply_context,packet.data,packet.length);
    }
}
/* SDM845 SLIMbus QMI, transported on the already discovered ADSP QRTR port. */
enum {
	SLIM_SELECT_INSTANCE = 0x20,
	SLIM_SET_POWER = 0x21,
	SLIM_ADSP_MASTER = 2,
	SLIM_INACTIVE = 1,
	SLIM_ACTIVE = 2,
};

struct slim_qmi {
	uint32_t node, port;
	uint16_t transaction, message, result, detail;
	bool replied;
};

static uint16_t
slim_u16(const uint8_t *p)
{
	return p[0] | (uint16_t)p[1] << 8;
}

static void
slim_receive_impl(void *ctx, uint32_t node, uint32_t port, const void *data, size_t len)
{
	struct slim_qmi *qmi = ctx;
	const uint8_t *p = data;
	if (qmi->replied || node != qmi->node || port != qmi->port ||
	    len < 7 || p[0] != 2 || slim_u16(p + 1) != qmi->transaction ||
	    slim_u16(p + 3) != qmi->message || slim_u16(p + 5) != len - 7) {
		return;
	}
	for (size_t i = 7; len - i >= 3;) {
		uint16_t size = slim_u16(p + i + 1);
		if (size > len - i - 3) {
			return;
		}
		if (p[i] == 2 && size == 4) {
			qmi->result = slim_u16(p + i + 3);
			qmi->detail = slim_u16(p + i + 5);
			qmi->replied = true;
			return;
		}
		i += 3 + size;
	}
}

static int
slim_request(struct mi8_glink *link, const struct mi8_glink_cfg *cfg,
    const struct redwood_qrtr_ops *ops, struct redwood_qrtr_port *port,
    struct slim_qmi *qmi, uint8_t message, uint8_t value)
{
	/* QMI instance/power TLV is a u32. SELECT also carries ADSP's role. */
	uint8_t frame[21] = { 0, 0, 0, message, 0, 7, 0, 1, 4, 0,
		value, 0, 0, 0, 0x10, 4, 0, SLIM_ADSP_MASTER, 0, 0, 0 };
	size_t size = 14;
	if (message == SLIM_SELECT_INSTANCE) {
		frame[5] = 14;
		size = sizeof(frame);
	}
	qmi->transaction++;
	qmi->message = message;
	qmi->replied = false;
	frame[1] = qmi->transaction & 0xff;
	frame[2] = qmi->transaction >> 8;
	int error = ops->send(port, qmi->node, qmi->port, frame, size);
	if (error) {
		return error;
	}
	uint64_t deadline = now_us() + 1000000;
	do {
		capture_poll(link);
		if (qmi->replied) {
			say("<mi8-mic> QMI %#x value=%u result=%u detail=%u\n",
			    message, value, qmi->result, qmi->detail);
			return qmi->result ? EIO : 0;
		}
		cfg->sleep_us(cfg->ctx, 1000);
	} while (now_us() < deadline && audio_alive(cfg->ctx));
	return ETIMEDOUT;
}

enum {
	NGD_CFG = 0x00, NGD_STATUS = 0x04, NGD_INT_EN = 0x10,
	NGD_INT_STAT = 0x14, NGD_INT_CLR = 0x18, NGD_TX = 0x30, NGD_RX = 0x70,
	NGD_LADDR = 2, NGD_RX_READY = 1u << 30, NGD_TX_DONE = 1u << 31,
	NGD_TX_ERROR = 0x2e000000,
	SLIM_SRC_USER = 6, SLIM_DST_USER = 2, SLIM_MANAGER = 0xff,
};

static int
slim_pio_tx(vm_offset_t ngd, const uint8_t *frame, unsigned length)
{
	wr(ngd + NGD_INT_CLR, NGD_TX_DONE | NGD_TX_ERROR);
	for (unsigned i = 0; i < length; i += 4) {
		uint32_t word = 0;
		for (unsigned j = 0; j < 4 && i + j < length; j++) {
			word |= (uint32_t)frame[i + j] << (8 * j);
		}
		wr(ngd + NGD_TX + i, word);
	}
	uint64_t deadline = now_us() + 100000;
	do {
		uint32_t status = rd(ngd + NGD_INT_STAT);
		uint32_t complete = status & (NGD_TX_DONE | NGD_TX_ERROR);
		if (complete) {
			wr(ngd + NGD_INT_CLR, complete);
			if (status & NGD_TX_ERROR) {
				say("<mi8-mic> NGD TX error irq=%#x\n", status);
				return EIO;
			}
			return 0;
		}
		delay_for_interval(100, NSEC_PER_USEC);
	} while (now_us() < deadline);
	return ETIMEDOUT;
}

static unsigned
slim_pio_rx(vm_offset_t ngd, uint8_t frame[32], uint64_t deadline)
{
	do {
		if (rd(ngd + NGD_INT_STAT) & NGD_RX_READY) {
			uint32_t word = rd(ngd + NGD_RX);
			unsigned length = word & 31;
			for (unsigned i = 0; i < length; i++) {
				if (i && !(i & 3)) {
					word = rd(ngd + NGD_RX + i);
				}
				frame[i] = word >> ((i & 3) * 8);
			}
			wr(ngd + NGD_INT_CLR, NGD_RX_READY);
			if (length >= 3) {
				return length;
			}
		}
		delay_for_interval(100, NSEC_PER_USEC);
	} while (now_us() < deadline);
	return 0;
}

static int
slim_ngd_link(vm_offset_t ngd)
{
	if (rd(ngd + NGD_STATUS) & NGD_LADDR) {
		return 0;
	}
	uint8_t incoming[32];
	uint64_t deadline = now_us() + 400000;
	while (slim_pio_rx(ngd, incoming, deadline)) {
		if ((incoming[0] >> 5) == SLIM_SRC_USER && incoming[1] == 0) {
			const uint8_t reply[] = { SLIM_SRC_USER << 5 | 7, 1, SLIM_MANAGER,
				0xd9, 0xc5, 1, 1 };
			return slim_pio_tx(ngd, reply, sizeof(reply));
		}
	}
	return ETIMEDOUT;
}

extern void redwood_mic_pcm_shutdown(void);
static bool cap_running;
extern int redwood_mic_pcm_publish(void);
extern bool redwood_mic_pcm_wants(void);
extern bool redwood_mic_pcm_stopping(void);
extern void redwood_mic_pcm_write(const int16_t *, unsigned);

enum { CAP_AFE = 4, CAP_ASM = 7, CAP_ADM = 8, CAP_BASIC = 0x110e8,
	CAP_PORT = 0x4001, CAP_STREAM = 0x201, CAP_CHANNEL = 128,
	CAP_FRAMES = 960, CAP_BYTES = CAP_FRAMES * 2,
	CAP_READ = 0x10dac, CAP_READ_DONE = 0x10d9a };

struct capture_session {
	struct mi8_apr_reply core;
	struct mi8_apr_pending pending;
	struct mi8_glink *raw;
	const struct mi8_glink_cfg *cfg;
	uint32_t token;
};
static bool cap_dma_retained;

static uint32_t
cap_u32(const uint8_t *p)
{
	return slim_u16(p) | (uint32_t)slim_u16(p + 2) << 16;
}

static int
cap_xfer(struct capture_session *s, uint8_t svc, uint16_t local, uint16_t remote,
    uint32_t command, const void *data, size_t length, uint32_t response,
    unsigned minimum, unsigned maximum)
{
	uint8_t packet[96];
	size_t size;
	uint32_t token = ++s->token;
	int error = mi8_apr_expect(&s->pending, svc, local, remote, token, command,
	    response, minimum, maximum);
	if (!error) error = mi8_apr_encode_service(svc, local, remote, token, command,
	    data, length, packet, sizeof(packet), &size);
	if (!error) error = mi8_glink_raw_send(s->raw, packet, size, 500);
	if (error) return error;
	uint64_t deadline = now_us() + (command == CAP_READ ? 300000 : 800000);
	do {
		capture_poll(s->raw);
		if (s->pending.done) return s->pending.error;
		s->cfg->sleep_us(s->cfg->ctx, 1000);
	} while (now_us() < deadline && audio_alive(s->cfg->ctx));
	return ETIMEDOUT;
}

static int
cap_ack(struct capture_session *s, uint8_t svc, uint16_t local, uint16_t remote,
    uint32_t command, const void *data, size_t length)
{
	int error = cap_xfer(s, svc, local, remote, command, data, length, CAP_BASIC, 8, 8);
	if (error) {
		say("<mi8-mic> APR svc=%u command=%#x errno=%d dsp=%#x\n",
		    svc, command, error, s->pending.dsp_status);
	}
	return error;
}

/* The only DMA reader of this buffer is the CPU, after a matching READ_DONE. */
static int
cap_period(struct capture_session *s, const struct mi8_smmu_mapping *map,
    uint32_t handle, unsigned period, unsigned *frames, unsigned *peak)
{
	const uint64_t address = MI8_PCM_ADDRESS + 65536 + period * 4096;
	const uint32_t request[] = { (uint32_t)address, (uint32_t)(address >> 32), handle, CAP_BYTES, period };
	if (!*frames) {
		memset((uint8_t *)map->mem.buffer + 32768 + period * 4096, 0xa5, CAP_BYTES);
		mi8_audio_smmu_cache(32768 + period * 4096, CAP_BYTES);
	}
	int error = cap_xfer(s, CAP_ASM, CAP_STREAM, CAP_STREAM, CAP_READ,
	    request, sizeof(request), CAP_READ_DONE, 24, 64);
	if (error) return error;
	const uint8_t *p = s->pending.payload;
	unsigned bytes = cap_u32(p + 16), offset = cap_u32(p + 20);
	if (cap_u32(p) || cap_u32(p + 4) != (uint32_t)address ||
	    cap_u32(p + 8) != (uint32_t)(address >> 32) ||
	    cap_u32(p + 12) != handle || !bytes || (bytes | offset) & 1 ||
	    offset > CAP_BYTES || bytes > CAP_BYTES - offset) {
		say("<mi8-mic> bad PCM period status=%#x len=%u offset=%u\n", cap_u32(p), bytes, offset);
		return EPROTO;
	}
	uintptr_t va = (uintptr_t)map->mem.buffer + 32768 + period * 4096;
	for (uintptr_t cache = va; cache < va + CAP_BYTES; cache += 64) {
		__asm__ volatile("dc ivac, %0" : : "r"(cache) : "memory");
	}
	__asm__ volatile("dsb sy" ::: "memory");
	const int16_t *samples = (const int16_t *)(va + offset);
	if (!*frames) {
		unsigned unchanged = 0;
		for (unsigned i = 0; i < bytes / 2; i++)
			if ((uint16_t)samples[i] == 0xa5a5) unchanged++;
		struct mi8_smmu_fault fault = { 0 };
		(void)mi8_audio_smmu_faults(&fault);
		say("<mi8-mic> first DMA %u bytes, untouched=%u frames, SMMU GFSR=%#x FSR=%#x\n",
		    bytes, unchanged, fault.gfsr, fault.fsr);
		if (unchanged > bytes / 8) return EIO;
	}
	for (unsigned i = 0; i < bytes / 2; i++) {
		int32_t sample = samples[i];
		unsigned magnitude = sample < 0 ? -sample : sample;
		if (magnitude > *peak) *peak = magnitude;
	}
	redwood_mic_pcm_write(samples, bytes / 2);
	*frames += bytes / 2;
	return 0;
}

static int
cap_record(struct capture_session *s)
{
	struct mi8_smmu_mapping *map = mi8_audio_smmu_shared();
	if (!map) {
		say("<mi8-mic> capture SMMU refused: %s\n", mi8_audio_smmu_problem());
		return EIO;
	}
	static const struct {
		uint16_t port, length;
		uint32_t inband[3], module, parameter;
		uint16_t parameter_bytes, reserved;
		uint32_t version;
		uint16_t dev, bits, format, channels;
		uint8_t channel[8];
		uint32_t rate;
	} afe = {
		CAP_PORT, 36, { 0 }, 0x1020c, 0x10212, 24, 0,
		1, 0, 16, 0, 1, { CAP_CHANNEL }, 48000
	};
	_Static_assert(sizeof(afe) == 52, "SLIMbus AFE parameter ABI");
	const uint16_t afe_port[] = { CAP_PORT, 0 };
	const uint32_t asm_open[] = { 0, 0, 0x10c68, 0x10da5, 16 };
	const uint32_t share[] = { 0x10003, 0, (uint32_t)(MI8_PCM_ADDRESS + 65536),
		(uint32_t)((MI8_PCM_ADDRESS + 65536) >> 32), 65536 };
	const uint32_t encoder[] = { 0x10da3, 28, 0, 20, 0x100001, 48000, 1, 3, 0 };
	const uint32_t adm_open[] = { 0x00020000, 0xffff0000 | CAP_PORT, 0x10312,
		0x100001, 48000, 3, 0 };
	const uint32_t run[] = { 0, 0, 0 };
	uint32_t handle = 0;
	uint16_t copp = 0;
	bool mapped = false, map_attempted = false, opened = false, afe_on = false, adm = false;
	unsigned frames = 0, peak = 0, period = 0, reported = 0;
	const char *stage = "AFE SLIMbus config";
	int error = cap_ack(s, CAP_AFE, 0, 0, 0x100ef, &afe, sizeof(afe));
	if (error) goto done;

	stage = "AFE SLIMbus TX start";
	error = cap_ack(s, CAP_AFE, 0, 0, 0x100e5, afe_port, sizeof(afe_port));
	if (error) goto done;
	afe_on = true;

	stage = "ASM open read";
	error = cap_ack(s, CAP_ASM, CAP_STREAM, CAP_STREAM, 0x10db4, asm_open, sizeof(asm_open));
	if (error) goto done;
	opened = true;

	stage = "ASM map";
	map_attempted = true;
	error = cap_xfer(s, CAP_ASM, 0, 0, 0x10d92, share, sizeof(share), 0x10d93, 4, 4);
	if (error) goto done;
	handle = cap_u32(s->pending.payload);
	if (!handle) {
		error = EPROTO;
		goto done;
	}
	mapped = true;

	stage = "ASM PCM encoder";
	error = cap_ack(s, CAP_ASM, CAP_STREAM, CAP_STREAM, 0x10c10, encoder, sizeof(encoder));
	if (error) goto done;

	stage = "ADM live-recording COPP";
	error = cap_xfer(s, CAP_ADM, CAP_PORT, CAP_PORT, 0x10326, adm_open,
	    sizeof(adm_open), 0x10329, 8, 8);
	if (error) goto done;
	copp = slim_u16(s->pending.payload + 4);
	if (cap_u32(s->pending.payload) || copp == 0xffff) {
		error = EIO;
		goto done;
	}
	adm = true;

	stage = "ADM TX matrix route";
	const uint32_t route[] = { 1, 1, 0x10002, copp };
	error = cap_ack(s, CAP_ADM, 0, 0, 0x10325, route, sizeof(route));
	if (error) goto done;

	stage = "ASM run";
	error = cap_ack(s, CAP_ASM, CAP_STREAM, CAP_STREAM, 0x10daa, run, sizeof(run));
	if (error) goto done;
	say("<mi8-mic> PCM running 48 kHz mono S16 AFE=%#x COPP=%u\n", CAP_PORT, copp);
	stage = "ASM READ_DONE";
	while (redwood_mic_pcm_wants() && !(redwood_mic_pcm_stopping() || __atomic_load_n(&duplex_stop_requested,__ATOMIC_ACQUIRE)) && audio_alive(s->cfg->ctx)) {
		error = cap_period(s, map, handle, period, &frames, &peak);
		if (error) break;
		period = (period + 1) % 8;
		if (frames >= reported + 48000) {
			say("<mi8-mic> PCM frames=%u peak=%u\n", frames, peak);
			reported = frames;
			peak = 0;
		}
	}
done:
	say("<mi8-mic> recording end stage=%s error=%d frames=%u last_peak=%u\n", stage, error, frames, peak);
	bool closed = !opened || !cap_ack(s, CAP_ASM, CAP_STREAM, CAP_STREAM, 0x10bcd, NULL, 0);
	if (adm) (void)cap_ack(s, CAP_ADM, CAP_PORT, copp, 0x10327, NULL, 0);
	if (afe_on) (void)cap_ack(s, CAP_AFE, 0, 0, 0x100e6, afe_port, sizeof(afe_port));
	bool unmapped = !map_attempted || (mapped && closed &&
	    !cap_ack(s, CAP_ASM, 0, 0, 0x10d94, &handle, sizeof(handle)));
	if (!closed || !unmapped) {
		cap_dma_retained = true;
		return error ? error : EIO;
	}
	/* The speaker owns this mapping until both sessions stop. */
	return error;
}

struct wcd_capture {
	vm_offset_t ngd;
	uint8_t address, tid, page;
};

static int
wcd_element(struct wcd_capture *w, uint16_t element, uint8_t *value, bool read)
{
	uint16_t code = element << 4 | 8;
	uint8_t tid = ++w->tid;
	const uint8_t request[] = { 6, 0x60, w->address, tid, code & 255, code >> 8 };
	const uint8_t change[] = { 6, 0x68, w->address, code & 255, code >> 8, *value };
	int error = read ? slim_pio_tx(w->ngd, request, sizeof(request)) :
	    slim_pio_tx(w->ngd, change, sizeof(change));
	if (error || !read) return error;
	uint8_t response[32];
	unsigned n;
	uint64_t deadline = now_us() + 150000;
	while ((n = slim_pio_rx(w->ngd, response, deadline))) {
		if (n >= 5 && (response[0] >> 5) == 0 && response[1] == 0x64 && response[3] == tid) {
			*value = response[4];
			return 0;
		}
	}
	return ETIMEDOUT;
}

static int
wcd_set_page(struct wcd_capture *w, uint8_t page)
{
	if (w->page == page) return 0;
	int error = wcd_element(w, 0x800, &page, false);
	uint8_t actual = 0;
	if (!error) error = wcd_element(w, 0x800, &actual, true);
	if (!error && actual != page) error = EIO;
	if (!error) w->page = page;
	return error;
}

static int
wcd_update(struct wcd_capture *w, uint16_t reg, uint8_t mask, uint8_t bits)
{
	int error = wcd_set_page(w, reg >> 8);
	uint16_t element = 0x800 + (reg & 255);
	uint8_t value = 0;
	if (!error && mask != 255) error = wcd_element(w, element, &value, true);
	value = (value & ~mask) | bits;
	if (!error) error = wcd_element(w, element, &value, false);
	if (error) say("<mi8-mic> WCD register %#x errno=%d\n", reg, error);
	return error;
}

static int
wcd_enable_input(struct wcd_capture *w)
{
	static const struct {
		uint16_t reg;
		uint8_t mask, bits;
		uint16_t us;
	} steps[] = {
		{ 0x0009, 0xff, 0x01, 0 },     /* codec reset */
		{ 0x071b, 0xff, 0x19, 0 },     /* SIDO VOUT A */
		{ 0x071c, 0xff, 0x15, 1000 },  /* SIDO VOUT D */
		{ 0x0011, 0xff, 0x05, 0 },
		{ 0x0011, 0xff, 0x07, 0 },
		{ 0x0009, 0xff, 0x03, 0 },
		{ 0x0009, 0xff, 0x07, 0 },
		{ 0x0011, 0xff, 0x03, 0 },
		{ 0x0003, 0x03, 0x01, 0 },     /* 9.6 MHz */
		{ 0x0601, 0xc0, 0xc0, 1000 },  /* analog bias and pre-charge */
		{ 0x0601, 0x60, 0x00, 0 },
		{ 0x0711, 0xb3, 0x91, 0 },     /* external clock buffer, divide by two */
		{ 0x0d42, 0x01, 0x01, 0 },
		{ 0x0d41, 0x01, 0x01, 0 },
		{ 0x0002, 0x03, 0x00, 10 },
		{ 0x0603, 0x10, 0x10, 100 },
		{ 0x0622, 0xff, 0x63, 1000 },  /* MICBIAS1, 2750 mV per stock DT */
		{ 0x0d1e, 0x03, 0x01, 0 },    /* AMIC */
		{ 0x0d1d, 0x07, 0x03, 0 },    /* ADC3 */
		{ 0x0d3a, 0x03, 0x02, 0 },    /* DEC0 to TX0 */
		{ 0x0611, 0x40, 0x40, 0 },    /* hold ADC3 */
		{ 0x0610, 0x9f, 0x8c, 0 },    /* enable ADC3, gain 12 */
		{ 0x0a31, 0x2f, 0x24, 1000 }, /* DEC0 at 48 kHz */
		{ 0x0a34, 0xff, 0x00, 0 },    /* DEC0 digital unity */
		{ 0x0611, 0x40, 0x00, 0 },
	};
	for (unsigned i = 0; i < sizeof(steps) / sizeof(steps[0]); i++) {
		int error = wcd_update(w, steps[i].reg, steps[i].mask, steps[i].bits);
		if (error) return error;
		if (steps[i].us) delay_for_interval(steps[i].us, NSEC_PER_USEC);
	}
	return 0;
}

static int
slim_manager_ack(struct wcd_capture *w, uint8_t command, const uint8_t *payload,
    unsigned bytes, unsigned tid_index)
{
	uint8_t tid = ++w->tid, message[16] = { (SLIM_DST_USER << 5) | (bytes + 3),
		command, SLIM_MANAGER };
	memcpy(message + 3, payload, bytes);
	message[3 + tid_index] = tid;
	int error = slim_pio_tx(w->ngd, message, bytes + 3);
	if (error) return error;
	uint8_t response[32];
	unsigned n;
	uint64_t deadline = now_us() + 350000;
	while ((n = slim_pio_rx(w->ngd, response, deadline))) {
		if (n >= 5 && (response[0] >> 5) == SLIM_SRC_USER &&
		    response[1] == 0x25 && response[3] == tid) {
			return response[4] & 0x20 ? 0 : EIO;
		}
	}
	return ETIMEDOUT;
}

static int
wcd_tx_channel(struct wcd_capture *w, bool enable)
{
	const uint8_t commit[] = { 0, w->address };
	if (enable) {
		const uint8_t connect[] = { w->address, 0, CAP_CHANNEL, 0 };
		/* 16-bit samples, 12 samples per superframe (coefficient 3, exponent 2),
		 * isochronous transport, and 48 kHz presence-rate code 3. */
		const uint8_t define[] = { w->address, 0x24, 0x20, 0x83, 0, CAP_CHANNEL };
		int error = slim_manager_ack(w, 0x2c, connect, sizeof(connect), 3);
		say("<mi8-mic> SLIM TX0 connect errno=%d\n", error);
		if (error) return error;
		error = slim_manager_ack(w, 0x21, define, sizeof(define), 4);
		say("<mi8-mic> SLIM channel %u define errno=%d\n", CAP_CHANNEL, error);
		if (error) return error;
	} else {
		const uint8_t remove[] = { (2 << 6) | (w->address & 31), 0, CAP_CHANNEL };
		(void)slim_manager_ack(w, 0x23, remove, sizeof(remove), 1);
	}
	int error = slim_manager_ack(w, 0x24, commit, sizeof(commit), 0);
	if (!enable) {
		const uint8_t disconnect[] = { w->address, 0, 0 };
		(void)slim_manager_ack(w, 0x2e, disconnect, sizeof(disconnect), 2);
	}
	return error;
}

static int slim_wcd_address(vm_offset_t, uint8_t, uint8_t *);

static int
wcd_tx_port(struct wcd_capture *ifd, bool enable)
{
	const uint16_t elements[] = { 0x900, 0x901, 0x850 };
	uint8_t values[] = { enable ? 1 : 0, 0, enable ? 5 : 0 };
	int error = wcd_set_page(ifd, 0);
	for (unsigned i = 0; !error && i < sizeof(values); i++) {
		error = wcd_element(ifd, elements[i], &values[i], false);
		uint8_t actual = 0;
		if (!error) error = wcd_element(ifd, elements[i], &actual, true);
		if (!error && actual != values[i]) error = EIO;
		say("<mi8-mic> IFD TX0 element=%#x value=%#x readback=%#x errno=%d\n",
		    elements[i], values[i], actual, error);
	}
	return error;
}

static int
wcd_record(struct capture_session *s, vm_offset_t ngd, uint8_t address)
{
	uint8_t ifd_address;
	int error = slim_wcd_address(ngd, 0, &ifd_address);
	if (error) return error;
	struct wcd_capture codec = { .ngd = ngd, .address = address, .tid = 16 };
	struct wcd_capture ifd = { .ngd = ngd, .address = ifd_address, .tid = 64, .page = 0xff };
	error = wcd_enable_input(&codec);
	if (error) return error;
	error = wcd_tx_port(&ifd, true);
	if (!error) {
		error = wcd_tx_channel(&codec, true);
		if (!error) error = cap_record(s);
		int channel_off = wcd_tx_channel(&codec, false);
		if (!error) error = channel_off;
	}
	(void)wcd_tx_port(&ifd, false);
	(void)wcd_update(&codec, 0x0a31, 0x20, 0);
	(void)wcd_update(&codec, 0x0610, 0x80, 0);
	(void)wcd_update(&codec, 0x0622, 0xc0, 0);
	return error;
}


static int
slim_wcd_address(vm_offset_t ngd, uint8_t device, uint8_t *logical)
{
	const uint8_t query[] = { SLIM_DST_USER << 5 | 10, 0x0d, SLIM_MANAGER,
		1, 0, device, 0x50, 2, 0x17, 2 };
	uint8_t frame[32];
	int error = slim_pio_tx(ngd, query, sizeof(query));
	if (error) {
		return error;
	}
	uint8_t address = 0xff;
	uint64_t deadline = now_us() + 350000;
	unsigned length;
	while ((length = slim_pio_rx(ngd, frame, deadline))) {
		if (length >= 11 && (frame[0] >> 5) == SLIM_SRC_USER && frame[1] == 0x0e && frame[3] == 1) {
			say("<mi8-mic> WCD9340 EA reply %02x:%02x:%02x:%02x:%02x:%02x addr=%02x\n",
			    frame[4], frame[5], frame[6], frame[7], frame[8], frame[9], frame[10]);
			if (memcmp(frame + 4, query + 4, 6) == 0) {
				address = frame[10];
			}
			break;
		}
	}
	if (address == 0xff) {
		say("<mi8-mic> WCD9340 logical address unavailable (reply length=%u)\n", length);
		return ENXIO;
	}
	say("<mi8-mic> WCD9340 device %u logical address %#x\n", device, address);
	*logical = address;
	return 0;
}

static int
slim_wcd9340_id(vm_offset_t ngd, uint8_t *logical)
{
	uint8_t address, frame[32];
	int error = slim_wcd_address(ngd, 1, &address);
	if (error) return error;
	unsigned length;
	uint64_t deadline;

	/* Read the page selector first. Only read the ID window on page zero. */
	uint8_t values[5];
	const uint16_t elements[] = { 0x800, 0x821, 0x822, 0x823, 0x824 };
	for (unsigned i = 0; i < sizeof(values); i++) {
		uint16_t element = elements[i] << 4 | 8;
		uint8_t tid = 2 + i;
		const uint8_t request[] = { 6, 0x60, address, tid, element & 255, element >> 8 };
		error = slim_pio_tx(ngd, request, sizeof(request));
		if (error) {
			return error;
		}
		deadline = now_us() + 150000;
		bool replied = false;
		while ((length = slim_pio_rx(ngd, frame, deadline))) {
			if (length >= 5 && (frame[0] >> 5) == 0 && frame[1] == 0x64 && frame[3] == tid) {
				values[i] = frame[4];
				replied = true;
				break;
			}
		}
		if (!replied) {
			say("<mi8-mic> WCD9340 read of element %#x timed out\n", elements[i]);
			return ETIMEDOUT;
		}
		if (i == 0 && values[0] != 0) {
			say("<mi8-mic> WCD9340 page is %u; deferring ID read\n", values[0]);
			return EBUSY;
		}
	}
	say("<mi8-mic> WCD9340 chip ID major=%#x minor=%#x\n", slim_u16(values + 3), slim_u16(values + 1));
	*logical = address;
	return 0;
}

static int
slim_ngd_identify(struct capture_session *capture)
{
	vm_offset_t base = ml_io_map(0x171c0000, 0x2000);
	if (!base) {
		return ENOMEM;
	}
	uint32_t version = rd(base) >> 16;
	if (!version || version == 0xffff) {
		say("<mi8-mic> NGD unexpected version %#x\n", version);
		return ENXIO;
	}
	vm_offset_t ngd = base + 0x1000;
	uint32_t old_cfg = rd(ngd + NGD_CFG);
	uint32_t old_mask = rd(ngd + NGD_INT_EN);
	say("<mi8-mic> NGD version=%#x cfg=%#x status=%#x irq_mask=%#x\n",
	    version, old_cfg, rd(ngd + NGD_STATUS), old_mask);
	if (old_cfg & 6) {
		say("<mi8-mic> NGD DMA queues already enabled; leaving them alone\n");
		return EBUSY;
	}
	wr(ngd + NGD_INT_EN, old_mask | NGD_RX_READY | NGD_TX_DONE | NGD_TX_ERROR);
	wr(ngd + NGD_CFG, old_cfg | 1);
	int error = slim_ngd_link(ngd);
	say("<mi8-mic> NGD capability exchange errno=%d status=%#x\n", error, rd(ngd + NGD_STATUS));
	if (!error) {
		uint8_t address;
		error = slim_wcd9340_id(ngd, &address);
		if (!error && redwood_mic_pcm_wants()) error = wcd_record(capture, ngd, address);
	}
	wr(ngd + NGD_CFG, old_cfg);
	wr(ngd + NGD_INT_EN, old_mask);
	return error;
}

/* Board wiring from dipper's stock DT and the SDM845 TLMM pin table.
 * S4 is a fixed 1.8-V stub in the stock tree, so this probe leaves it alone.
 */
static int
slim_dipper_identify(struct capture_session *capture)
{
	const unsigned tlmm_north = 0x03900000, tlmm_east = 0x03500000;
	vm_offset_t reset = ml_io_map(tlmm_north + 64 * 0x1000, 0x1000);
	vm_offset_t bus = ml_io_map(tlmm_east + 70 * 0x1000, 0x2000);
	if (!reset || !bus) {
		return ENOMEM;
	}
	uint32_t clock = 0;
	rail_position("lnbclka2", 0, &clock, false);
	say("<mi8-mic> WCD9340 extclk cmd-db address=%#x\n", clock);
	if (!clock || !rpmh_write("wcd9340 extclk", clock + 4, 1)) {
		return EIO;
	}

	uint32_t reset_cfg = rd(reset);
	uint32_t reset_out = rd(reset + 4) & 2;
	uint32_t bus_cfg[2] = { rd(bus), rd(bus + 0x1000) };
	say("<mi8-mic> GPIO64 cfg=%#x out=%u SLIM mux GPIO70=%u GPIO71=%u\n",
	    reset_cfg, reset_out >> 1, (bus_cfg[0] >> 2) & 15, (bus_cfg[1] >> 2) & 15);
	for (unsigned i = 0; i < 2; i++) {
		wr(bus + i * 0x1000, (bus_cfg[i] & ~0x3cu) | (1u << 2));
	}
	wr(reset + 4, 0);
	/* GPIO mode, 8 mA, pull-down, enable output. */
	wr(reset, (1u << 9) | (3u << 6) | 1);
	delay_for_interval(20, NSEC_PER_MSEC);
	wr(reset + 4, 2);
	delay_for_interval(30, NSEC_PER_MSEC);

	int error = slim_ngd_identify(capture);

	wr(reset + 4, reset_out);
	wr(reset, reset_cfg);
	for (unsigned i = 0; i < 2; i++) {
		wr(bus + i * 0x1000, bus_cfg[i]);
	}
	if (!rpmh_write("wcd9340 extclk", clock + 4, 0) && !error) {
		error = EIO;
	}
	return error;
}


static void
slim_apr_reply(void *ctx, const void *packet, size_t bytes)
{
	struct capture_session *session = ctx;
	if (session->pending.token && !session->pending.done)
		(void)mi8_apr_receive_service(&session->pending, packet, bytes);
	else
		(void)mi8_apr_receive(&session->core, packet, bytes);
}

static int
slim_apr_state(struct mi8_glink *raw, const struct mi8_glink_cfg *cfg,
    struct mi8_apr_reply *reply, uint32_t token)
{
	enum { get_state = 0x0001290c };
	struct mi8_glink_channel_status status;
	uint64_t deadline = now_us() + 3000000;
	int error;
	do {
		capture_poll(raw);
		error = mi8_glink_raw_status(raw, &status);
		if (error != EAGAIN) break;
		cfg->sleep_us(cfg->ctx, 1000);
	} while (now_us() < deadline && audio_alive(cfg->ctx));
	if (error) return error;
	say("<mi8-mic> APR open while QRTR is up, local=%u remote=%u\n",
	    status.local_cid, status.remote_cid);
	uint8_t packet[20];
	mi8_apr_begin(reply, get_state, token);
	error = mi8_apr_encode_request(packet, token, get_state);
	if (!error) error = mi8_glink_raw_send(raw, packet, sizeof(packet), 1000);
	if (error) return error;
	deadline = now_us() + 1000000;
	do {
		capture_poll(raw);
		if (reply->done) {
			say("<mi8-mic> APR core state=%u error=%d while SLIMbus power is held\n",
			    reply->state, reply->error);
			return reply->error ? reply->error : reply->state == 1 ? 0 : EAGAIN;
		}
		cfg->sleep_us(cfg->ctx, 1000);
	} while (now_us() < deadline && audio_alive(cfg->ctx));
	return ETIMEDOUT;
}

/*
 * Probe the SDM845 ADSP's SLIMbus controller service via the existing QRTR
 * transport. Linux qcom-ngd-ctrl identifies the service as 0x301, v1, inst 0.
 * Run before any APR channel is opened: the two transports share SMEM FIFOs.
 */
static bool
adsp_slimbus_probe(const struct mi8_glink_cfg *cfg)
{
	enum { slimbus_service = 0x301, service_version = 1, probe_ms = 3000 };
	struct mi8_qrtr_server servers[16];
	struct slim_qmi qmi = { 0 };
    struct mi8_glink *link=duplex_link;
    struct mi8_glink *raw=link;
    if (!link) return false;
    static struct capture_session session;
    memset(&session,0,sizeof(session));
    session.cfg=cfg;
    session.raw=link;
    session.token=0x20000000;
    duplex_reply_context=&session;
    int error=0;
	bool found = false;
	if (!error) {
		uint64_t deadline = now_us() + probe_ms * 1000ull;
		say("<mi8-mic> waiting for ADSP QRTR service 0x301 v1 instance 0\n");
		do {
			capture_poll(link);
			int count = mi8_glink_qrtr_servers(link, servers, sizeof(servers) / sizeof(servers[0]));
			for (int i = 0; i < count; i++) {
				const struct mi8_qrtr_server *server = &servers[i];
				if (server->service == slimbus_service && server->version == service_version &&
				    server->instance == 0) {
					say("<mi8-mic> SLIMbus service found: node=%u port=%u\n", server->node, server->port);
					qmi.node = server->node;
					qmi.port = server->port;
					found = true;
					break;
				}
			}
			if (found) {
				break;
			}
			cfg->sleep_us(cfg->ctx, 1000);
		} while (now_us() < deadline && audio_alive(cfg->ctx));
	}

	if (!found) {
		say("<mi8-mic> SLIMbus service not observed: GLINK start errno=%d, ADSP alive=%d\n",
		    error, audio_alive(cfg->ctx));
	}
	if (found) {
		const struct redwood_qrtr_ops *ops = mi8_glink_qrtr_ops(link);
		struct redwood_qrtr_port *port = ops->open(slim_receive, NULL, &qmi);
		if (!port) {
			error = ENOMEM;
		} else {
			error = slim_request(link, cfg, ops, port, &qmi, SLIM_SELECT_INSTANCE, 0);
			say("<mi8-mic> SLIMbus select instance errno=%d\n", error);
			if (!error && !(redwood_mic_pcm_stopping() || __atomic_load_n(&duplex_stop_requested,__ATOMIC_ACQUIRE)))
				error = redwood_mic_pcm_publish();
			if (error == EALREADY) error=0;
			if (!error) {
				say("<mi8-mic> CoreAudio capture device ready; waiting for input to open\n");
				while (!(redwood_mic_pcm_stopping() || __atomic_load_n(&duplex_stop_requested,__ATOMIC_ACQUIRE)) && audio_alive(cfg->ctx)) {
					capture_poll(link);
					if (!redwood_mic_pcm_wants()) {
						cfg->sleep_us(cfg->ctx, 10000);
						continue;
					}
					say("<mi8-mic> CoreAudio opened /dev/redwood-mic\n");
					error = slim_request(link, cfg, ops, port, &qmi, SLIM_SET_POWER, SLIM_ACTIVE);
					session.pending.token = 0;
					if (!error) error = slim_apr_state(raw, cfg, &session.core, ++session.token);
					if (!error) error = slim_dipper_identify(&session);
					int off = slim_request(link, cfg, ops, port, &qmi, SLIM_SET_POWER, SLIM_INACTIVE);
					say("<mi8-mic> capture stop errno=%d, SLIMbus inactive errno=%d\n", error, off);
					if (error || off || cap_dma_retained) {
						if (!error) error = off ? off : EIO;
						break;
					}
				}
			}
			ops->close(port);
		}
		say("<mi8-mic> WCD9340 identification errno=%d\n", error);
	}
	return found && !error;
}

static void
duplex_capture_worker(__unused void *arg,__unused wait_result_t result)
{
    bool okay=adsp_slimbus_probe(&duplex_cfg);
    say("<mi8-duplex> capture worker ended protocol=%u retained_dma=%u\n",
        (unsigned)okay,(unsigned)cap_dma_retained);
    __atomic_store_n(&duplex_running,false,__ATOMIC_RELEASE);
    thread_terminate(current_thread());
}
bool
mi8_duplex_start(struct mi8_glink *link,const struct mi8_glink_cfg *cfg)
{
    if (__atomic_load_n(&duplex_running,__ATOMIC_ACQUIRE)) return false;
    duplex_link=link;
    duplex_cfg=*cfg;
    duplex_head=duplex_tail=0;
    duplex_reply_context=NULL;
    __atomic_store_n(&duplex_stop_requested,false,__ATOMIC_RELEASE);
    __atomic_store_n(&duplex_running,true,__ATOMIC_RELEASE);
    if (kernel_thread_start(duplex_capture_worker,NULL,&duplex_thread)!=KERN_SUCCESS) {
        __atomic_store_n(&duplex_running,false,__ATOMIC_RELEASE);
        return false;
    }
    say("<mi8-duplex> capture shares ADSP; capture IOVA offset 65536, buffer offset 32768, ASM session 2\n");
    return true;
}
bool
mi8_duplex_stop(bool pas_shutdown)
{
    __atomic_store_n(&duplex_stop_requested,true,__ATOMIC_RELEASE);
    uint64_t until=now_us()+3000000;
    while ((__atomic_load_n(&duplex_running,__ATOMIC_ACQUIRE) ||
        (duplex_thread && thread_is_active(duplex_thread))) && now_us()<until)
        delay_for_interval(1,NSEC_PER_MSEC);
    if (__atomic_load_n(&duplex_running,__ATOMIC_ACQUIRE) ||
        (duplex_thread && thread_is_active(duplex_thread))) return false;
    if (duplex_thread) {thread_deallocate(duplex_thread);duplex_thread=NULL;}
    duplex_reply_context=NULL;
    if (pas_shutdown) cap_dma_retained=false;
    return !cap_dma_retained;
}
