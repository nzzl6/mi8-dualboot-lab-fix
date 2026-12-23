/* RFC 1321 MD5, used only for the WPA descriptor-1 MIC. */
struct lx_md5 {
	uint32_t words[4];
	uint64_t bytes;
	uint8_t block[64];
};

static void
md5_block(struct lx_md5 *md5)
{
	static const uint32_t constants[64] = {
		0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,
		0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
		0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,
		0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
		0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,
		0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
		0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,
		0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391,
	};
	static const uint8_t shifts[4][4] = {{7,12,17,22},{5,9,14,20},{4,11,16,23},{6,10,15,21}};
	uint32_t m[16];
	uint32_t a = md5->words[0], b = md5->words[1], c = md5->words[2], d = md5->words[3];
	for (unsigned i = 0; i < 16; i++) {
		const uint8_t *p = md5->block + 4 * i;
		m[i] = p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
	}
	for (unsigned i = 0; i < 64; i++) {
		uint32_t f;
		unsigned k;
		switch (i / 16) {
		case 0: f = (b & c) | (~b & d); k = i; break;
		case 1: f = (b & d) | (c & ~d); k = (5*i+1) % 16; break;
		case 2: f = b ^ c ^ d; k = (3*i+5) % 16; break;
		default: f = c ^ (b | ~d); k = (7*i) % 16; break;
		}
		uint32_t next = b + rol(a + f + constants[i] + m[k], shifts[i/16][i%4]);
		a = d;
		d = c;
		c = b;
		b = next;
	}
	md5->words[0] += a;
	md5->words[1] += b;
	md5->words[2] += c;
	md5->words[3] += d;
}

static void
md5_init(struct lx_md5 *md5)
{
	*md5 = (struct lx_md5) { .words = {0x67452301,0xefcdab89,0x98badcfe,0x10325476} };
}

static void
md5_update(struct lx_md5 *md5, const uint8_t *bytes, unsigned length)
{
	while (length) {
		unsigned at = (unsigned)(md5->bytes % 64);
		unsigned take = 64 - at < length ? 64 - at : length;
		memcpy(md5->block + at, bytes, take);
		md5->bytes += take;
		bytes += take;
		length -= take;
		if (at + take == 64) md5_block(md5);
	}
}

static void
md5_final(uint8_t out[16], struct lx_md5 *md5)
{
	uint8_t padding[72] = {0x80};
	uint64_t bits = md5->bytes * 8;
	unsigned used = (unsigned)(md5->bytes % 64);
	unsigned pad = (used < 56 ? 56 : 120) - used;
	for (unsigned i = 0; i < 8; i++) padding[pad+i] = (uint8_t)(bits >> (i*8));
	md5_update(md5, padding, pad + 8);
	for (unsigned i = 0; i < 16; i++) out[i] = (uint8_t)(md5->words[i/4] >> (8*(i%4)));
	memset(md5, 0, sizeof(*md5));
}

static void
mic_md5(const uint8_t key[16], const uint8_t *const pieces[],
    const unsigned lengths[], uint8_t mic[16])
{
	struct lx_md5 state;
	uint8_t pad[64], inner[16];

	memset(pad, 0x36, sizeof(pad));
	for (unsigned i = 0; i < 16; i++) pad[i] ^= key[i];
	md5_init(&state);
	md5_update(&state, pad, sizeof(pad));
	for (unsigned i = 0; i < 3; i++) md5_update(&state, pieces[i], lengths[i]);
	md5_final(inner, &state);
	for (unsigned i = 0; i < sizeof(pad); i++) pad[i] ^= 0x36 ^ 0x5c;
	md5_init(&state);
	md5_update(&state, pad, sizeof(pad));
	md5_update(&state, inner, sizeof(inner));
	md5_final(mic, &state);
	memset(pad, 0, sizeof(pad));
	memset(inner, 0, sizeof(inner));
}

/* Descriptor 1 uses RC4 with IV || KEK and discards the first 256 bytes.
 * Only the authenticated EAPOL receive path calls this decoder. */
static void
unwrap_rc4(const uint8_t iv[16], const uint8_t kek[16], const uint8_t *input,
    unsigned length, uint8_t *out)
{
	uint8_t key[32], state[256];
	memcpy(key, iv, 16);
	memcpy(key + 16, kek, 16);
	for (unsigned i = 0; i < 256; i++) state[i] = (uint8_t)i;
	uint8_t j = 0;
	for (unsigned i = 0; i < 256; i++) {
		j = (uint8_t)(j + state[i] + key[i % sizeof(key)]);
		uint8_t old = state[i];
		state[i] = state[j];
		state[j] = old;
	}
	uint8_t i = 0;
	j = 0;
	for (unsigned n = 0; n < 256 + length; n++) {
		i++;
		j = (uint8_t)(j + state[i]);
		uint8_t old = state[i];
		state[i] = state[j];
		state[j] = old;
		if (n >= 256) {
			out[n - 256] = input[n - 256] ^ state[(uint8_t)(state[i] + state[j])];
		}
	}
	memset(key, 0, sizeof(key));
	memset(state, 0, sizeof(state));
}

