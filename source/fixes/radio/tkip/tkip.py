from pathlib import Path
import sys

source = Path(sys.argv[1]) / "wifi/lx/src"

def replace(text, old, new, count=1):
    if text.count(old) != count:
        raise ValueError(f"Expected {count} matches for {old!r}")
    return text.replace(old, new)

path = source / "lx_wpa.h"
text = path.read_text()
text = replace(text, "\tunsigned rsn_length;", "\tunsigned group_key_bytes;\t/* negotiated GTK size, zero selects CCMP */\n\tunsigned rsn_length;")
path.write_text(text)

path = source / "lx_wpa.c"
text = path.read_text()
text = replace(text, "e[1] - 6u <= sizeof(wpa->group)) {",
    "e[1] - 6u == (wpa->group_key_bytes ? wpa->group_key_bytes : 16u) &&\n\t\t    e[1] - 6u <= sizeof(wpa->group)) {")
path.write_text(text)

path = source / "lx_80211.c"
text = path.read_text()
text = replace(text, '''	if (*group_cipher != 4) {
		return ("it ciphers frames to everybody with something other than CCMP (TKIP, for old stations), which is not done here");
	}''', '''	if (*group_cipher != 4 && *group_cipher != 2) {
		return ("it requires an unsupported group cipher");
	}''')
text = replace(text, '''	struct ieee80211_key_conf *conf = kzalloc(sizeof(*conf) + 16, GFP_KERNEL);

	if (conf == NULL) {''', '''	bool tkip = !pairwise && radio->wpa.group_key_bytes == 32;
	unsigned length = tkip ? 32 : 16;
	if (!pairwise && radio->wpa.group_length != length) {
		*error = -EINVAL;
		return NULL;
	}
	struct ieee80211_key_conf *conf = kzalloc(sizeof(*conf) + length, GFP_KERNEL);

	if (conf == NULL) {''')
text = replace(text, '\tconf->cipher = WLAN_CIPHER_SUITE_CCMP;', '\tconf->cipher = tkip ? WLAN_CIPHER_SUITE_TKIP : WLAN_CIPHER_SUITE_CCMP;')
text = replace(text, '\tconf->keylen = 16;', '\tconf->keylen = (uint8_t)length;')
text = replace(text, '\tconf->icv_len = 8;', '\tconf->icv_len = tkip ? 4 : 8;')
text = replace(text, '\tmemcpy(conf->key, key, 16);', '''	memcpy(conf->key, key, 16);
	if (tkip) {
		/* GTK Michael keys are sent in the authenticator's TX/RX order. */
		memcpy(conf->key + 16, key + 24, 8);
		memcpy(conf->key + 24, key + 16, 8);
	}''')
text = replace(text, 'explicit_bzero((*conf)->key, 16);', 'explicit_bzero((*conf)->key, (*conf)->keylen);')
text = replace(text, '\t\tradio->wpa.rsn_length = 22;', '\t\tradio->wpa.rsn_length = 22;\n\t\tradio->wpa.group_key_bytes = group_cipher == 2 ? 32 : 16;')
text = replace(text, 'passphrase and CCMP: it can be joined', 'passphrase and CCMP pairwise: it can be joined')
text = replace(text, '\t\tif (obstacle != NULL || channel == NULL',
    '\t\tif (!obstacle) lx_tell("lx: negotiated CCMP pairwise and %s group\\n", group_cipher == 2 ? "TKIP" : "CCMP");\n\t\tif (obstacle != NULL || channel == NULL')
# Escape the C newline in the generated log statement.
text = text.replace('%s group\n",', '%s group\\n",')
path.write_text(text)
