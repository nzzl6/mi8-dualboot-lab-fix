"""Static open-system WEP for the dipper ath10k port. Apply after TKIP.
No fallback from WPA/RSN. The Apple cipher IDs and capability bit follow
OpenIntelWireless/itlwm include/Airport/apple80211_var.h.
"""
from pathlib import Path
import sys

root = Path(sys.argv[1])
apple = root / 'xnu-src/xnu-8796.121.2/bsd/dev/redwood_apple80211.c'
lx = root / 'wifi/lx/src/lx_80211.c'


def patch(text, old, new):
    if text.count(old) != 1:
        raise ValueError(old)
    return text.replace(old, new)


# Preserve the binary join layout. Only this explicit mode reads the key
# index from pmk[0]. Key bytes use the existing, wiped passphrase buffer.
common = '#define MI8_STATIC_WEP 2\n'
a = apple.read_text()
a = patch(a, '#define CIPHER_PMK', common + '#define CIPHER_PMK')
a = patch(a, 'has[] = { 1, 2, 3,', 'has[] = { 0, 1, 2, 3,')
a = patch(a, 'if (asked->key_length == 0) {', '''if ((asked->key_cipher == 1 && asked->key_length == 5) ||
	    (asked->key_cipher == 2 && asked->key_length == 13)) {
		if (asked->key_index > 3 || asked->auth_upper != 0) {
			error = ENOTSUP;
			goto out;
		}
		what->security = MI8_STATIC_WEP;
		what->pmk[0] = (uint8_t)asked->key_index;
		what->passphrase_length = (uint8_t)asked->key_length;
		memcpy(what->passphrase, asked->key, asked->key_length);
	} else if (asked->key_length == 0) {''')

s = lx.read_text()
s = patch(s, 'uint8_t rsn[24];', 'bool mi8_wep;\n\tuint8_t rsn[24];')
s = patch(s, 'static const uint8_t wmm[4]', common + 'static const uint8_t wmm[4]')
s = patch(s, 'control.hw_key = radio->pairwise_key;', 'control.hw_key = radio->mi8_wep ? radio->group_key : radio->pairwise_key;')
s = patch(s, 'radio->eapol++;', 'if (radio->mi8_wep) return;\n\tradio->eapol++;')
s = patch(s, 'if (what->security != REDWOOD_STA_WPA2_PSK) {', '''const bool wep = what->security == MI8_STATIC_WEP;
	if (wep && ((what->passphrase_length != 5 && what->passphrase_length != 13) ||
	    what->pmk[0] > 3)) return (EINVAL);
	if (!wep && what->security != REDWOOD_STA_WPA2_PSK) {''')
s = patch(s, 'obstacle = protection(target, &group_cipher, &pairwise_cipher);', '''radio->mi8_wep = wep;
		if (wep) {
			static const uint8_t wpa_ie[4] = {0,0x50,0xf2,1};
			if (!(target->capability & 0x10) ||
			    element(target->elements, target->elements_length, 48) ||
			    vendor_element(target->elements, target->elements_length, wpa_ie)) {
				error = ENOTSUP;
				goto out;
			}
			obstacle = NULL;
		} else {
			obstacle = protection(target, &group_cipher, &pairwise_cipher);
		}''')
s = patch(s, 'if (!obstacle) lx_tell("lx: negotiated', 'if (!wep && !obstacle) lx_tell("lx: negotiated')
s = patch(s, 'obstacle == NULL ? "WPA2 with a "', 'wep ? "static WEP" : obstacle == NULL ? "WPA2 with a "')
s = patch(s, 'if (what->passphrase_length != 0) {', 'if (!wep) {\n\t\tif (what->passphrase_length != 0) {')
s = patch(s, "/* the access point's address, and its channel, 20 MHz wide */", "}\n\t\t/* the access point's address, and its channel, 20 MHz wide */")
s = patch(s, 'memcpy(at, radio->rsn, 22);\n\tat += 22;', 'if (!radio->mi8_wep) {\n\t\tmemcpy(at, radio->rsn, 22);\n\t\tat += 22;\n\t}')
s = s.replace('if (radio->wpa.pairwise_key_bytes != 32 && element', 'if (!radio->mi8_wep && radio->wpa.pairwise_key_bytes != 32 && element')
s = patch(s, 'if (radio->wpa.pairwise_key_bytes == 32) {', 'if (radio->mi8_wep || radio->wpa.pairwise_key_bytes == 32) {')
s = patch(s, '/* the handshake: the access point begins it;', r'''if (wep) {
			unsigned n = what->passphrase_length;
			struct ieee80211_key_conf *key = kzalloc(sizeof(*key) + n, GFP_KERNEL);
			if (!key) { error = ENOMEM; goto out; }
			key->cipher = n == 5 ? WLAN_CIPHER_SUITE_WEP40 : WLAN_CIPHER_SUITE_WEP104;
			key->keylen = n;
			key->keyidx = what->pmk[0];
			key->iv_len = key->icv_len = 4;
			key->link_id = -1;
			memcpy(key->key, what->passphrase, n);
			/* ath10k installs a station's static key for both group and unicast. */
			mutex_lock(&radio->wiphy->mtx);
			ret = radio->ops->set_key(hw, SET_KEY, vif, NULL, key);
			if (!ret && radio->ops->set_default_unicast_key)
				radio->ops->set_default_unicast_key(hw, vif, key->keyidx);
			mutex_unlock(&radio->wiphy->mtx);
			if (ret) {
				explicit_bzero(key->key, n);
				kfree(key);
				error = ret < 0 ? -ret : EIO;
				goto out;
			}
			radio->group_key = key;
			lx_tell("mi8-wifi: static WEP key installed\n");
		} else {
		/* the handshake: the access point begins it;''')
s = patch(s, 'if (ret != 0 || (ret = station_state(radio, IEEE80211_STA_ASSOC, IEEE80211_STA_AUTHORIZED))', '}\n\t\tif (ret != 0 || (ret = station_state(radio, IEEE80211_STA_ASSOC, IEEE80211_STA_AUTHORIZED))')
apple.write_text(a)
lx.write_text(s)

