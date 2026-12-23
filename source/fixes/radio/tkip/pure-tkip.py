from pathlib import Path
import sys

src = Path(sys.argv[1]) / 'wifi/lx/src'
def change(text, old, new, count=1):
    if text.count(old) != count:
        raise ValueError((old, text.count(old), count))
    return text.replace(old, new)

p = src/'lx_wpa.h'
s = p.read_text()
s = change(s, '\tunsigned group_key_bytes;', '\tunsigned pairwise_key_bytes;\t/* zero or 16 for CCMP, 32 for TKIP */\n\tunsigned group_key_bytes;')
s = change(s, 'unsigned char pairwise[16];', 'unsigned char pairwise[32];')
p.write_text(s)

p = src/'lx_wpa.c'
s = p.read_text()
tag = 'static void\nmic_of('
s = change(s, tag, (Path(__file__).parent/'legacy_crypto.c.inc').read_text()+tag)
s = change(s, '#define AT_RSC', '#define AT_IV\t\t49\n#define AT_RSC')
s = change(s, '\thmac_sha1(wpa->kck, 16, pieces, lengths, 3, digest);', '''	if ((message[AT_INFO + 1] & INFO_VERSION) == 1) {
		mic_md5(wpa->kck, pieces, lengths, mic);
		return;
	}
	hmac_sha1(wpa->kck, 16, pieces, lengths, 3, digest);''')
s = change(s, 'data[76], keys[48]', 'data[76], keys[64]')
s = change(s, 'memcpy(wpa->pairwise, keys + 32, 16);','memcpy(wpa->pairwise, keys + 32, wpa->pairwise_key_bytes == 32 ? 32 : 16);')
s = change(s, 'unsigned info, body, data_length, difference = 0;', 'unsigned info, body, data_length, clear_length, version, difference = 0;')
s = change(s, '''	if ((info & INFO_VERSION) != 2) {
		*why = "its key descriptor is not version 2 (the network wants another kind of key management)";''', '''	version = wpa->pairwise_key_bytes == 32 ? 1 : 2;
	if ((info & INFO_VERSION) != version) {
		*why = "its key descriptor version does not match the negotiated pairwise cipher";''')
s = change(s, 'answer(wpa, message, 2 |', 'answer(wpa, message, version |', 3)
s = change(s, '''	if (!(info & INFO_ENCRYPTED) || aes_unwrap(wpa->kek, message + AT_DATA, data_length, data) != 0) {
		*why = "its key data does not unwrap";
		return (LX_WPA_BAD);
	}
	if (group_key(wpa, data, data_length - 8, message + AT_RSC) != 0) {''', '''	if (!(info & INFO_ENCRYPTED) || data_length == 0) {
		*why = "its key data is missing or is not encrypted";
		return (LX_WPA_BAD);
	}
	if (version == 1) {
		unwrap_rc4(message + AT_IV, wpa->kek, message + AT_DATA, data_length, data);
		clear_length = data_length;
	} else {
		if (aes_unwrap(wpa->kek, message + AT_DATA, data_length, data) != 0) {
			*why = "its key data does not unwrap";
			return (LX_WPA_BAD);
		}
		clear_length = data_length - 8;
	}
	if (group_key(wpa, data, clear_length, message + AT_RSC) != 0) {''')
p.write_text(s)

p = src/'lx_80211.c'
s = p.read_text()
s = change(s, 'protection(const struct lx_target *target, unsigned *group_cipher)', 'protection(const struct lx_target *target, unsigned *group_cipher, unsigned *pairwise_cipher)')
s = change(s, 'bool ccmp = false, passphrase = false;', 'bool ccmp = false, tkip = false, passphrase = false;')
s = change(s, '\t\tccmp |= at[0]', '''		tkip |= at[0] == 0x00 && at[1] == 0x0f && at[2] == 0xac && at[3] == 2;
		ccmp |= at[0]''')
s = change(s, '''	if (!ccmp) {
		return ("it does not offer CCMP");
	}''', '''	if (!ccmp && !tkip) {
		return ("it offers neither CCMP nor TKIP");
	}
	*pairwise_cipher = ccmp ? 4 : 2;''')
s = change(s, '\tradio->rsn[7] = (uint8_t)group_cipher;', '\tradio->rsn[7] = (uint8_t)group_cipher;\n\tradio->rsn[13] = radio->wpa.pairwise_key_bytes == 32 ? 2 : 4;')
s = change(s, 'bool tkip = !pairwise && radio->wpa.group_key_bytes == 32;', 'bool tkip = (pairwise ? radio->wpa.pairwise_key_bytes : radio->wpa.group_key_bytes) == 32;')
s = change(s, 'unsigned group_cipher = 0, length, tried_count = 0;', 'unsigned group_cipher = 0, pairwise_cipher = 0, length, tried_count = 0;')
s = change(s, 'protection(target, &group_cipher)', 'protection(target, &group_cipher, &pairwise_cipher)')
s = change(s, '\t\tradio->wpa.group_key_bytes = group_cipher == 2 ? 32 : 16;', '\t\tradio->wpa.group_key_bytes = group_cipher == 2 ? 32 : 16;\n\t\tradio->wpa.pairwise_key_bytes = pairwise_cipher == 2 ? 32 : 16;')
s = change(s, 'passphrase and CCMP pairwise: it can be joined', 'passphrase: it can be joined')
s = change(s, 'negotiated CCMP pairwise and %s group\\n", group_cipher', 'negotiated %s pairwise and %s group\\n", pairwise_cipher == 2 ? "TKIP" : "CCMP", group_cipher')
s = change(s, 'if (element(target->elements, target->elements_length, 45) != NULL && band->ht_cap.ht_supported)', 'if (radio->wpa.pairwise_key_bytes != 32 && element(target->elements, target->elements_length, 45) != NULL && band->ht_cap.ht_supported)')
s = change(s, 'if (element(target->elements, target->elements_length, 191) != NULL && band->vht_cap.vht_supported)', 'if (radio->wpa.pairwise_key_bytes != 32 && element(target->elements, target->elements_length, 191) != NULL && band->vht_cap.vht_supported)')
s = change(s, '\tradio->width = 20;\n\tif (!lx_os_option', '''	radio->width = 20;
	if (radio->wpa.pairwise_key_bytes == 32) {
		def->width = NL80211_CHAN_WIDTH_20_NOHT;
		return;
	}
	if (!lx_os_option''')
p.write_text(s)
