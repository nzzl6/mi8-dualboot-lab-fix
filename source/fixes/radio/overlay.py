from pathlib import Path
import sys
root=Path(sys.argv[1])
lx=root/'wifi/lx/src/lx_80211.c'
sta=root/'xnu-src/xnu-8796.121.2/bsd/dev/redwood_sta.c'
def sub(a,b,n=1):
    global s
    assert s.count(a)==n,(a,s.count(a))
    s=s.replace(a,b)
s=lx.read_text()
sub('volatile int answer;', '''volatile int answer;
	uint8_t expected_reply;
	unsigned long long scan_finished;
	struct redwood_sta_scan last_scan;''')
sub('/* A management frame from', '''static bool
reply_matches(uint8_t expected, uint8_t subtype, int previous)
{
	return subtype == 0xc0 || subtype == 0xa0 ||
	    (expected == subtype && previous == ANSWER_NONE);
}

/* A management frame from''')
sub('''		lx_os_lock();
		radio->aid =''','''		lx_os_lock();
		if (!reply_matches(radio->expected_reply, f[0], radio->answer)) {
			lx_os_unlock();
			return;
		}
		radio->aid =''')
sub('''		lx_os_unlock();
	} else if (f[0] == 0xd0''','''		radio->answer = answer;
		radio->answer_status = (uint16_t)status;
		lx_os_wakeup(&radio->answer);
		lx_os_unlock();
		return;
	} else if (f[0] == 0xd0''')
sub('''	if (answer != ANSWER_NONE) {
		lx_os_lock();''','''	if (answer != ANSWER_NONE) {
		lx_os_lock();
		if (!reply_matches(radio->expected_reply, f[0], radio->answer)) {
			lx_os_unlock();
			return;
		}''')
for size,kind in [('30','0xb0'),('28 + 300','0x10')]:
    sub(f'''\t\t\tradio->answer = ANSWER_NONE;
			if ((skb = frame_new(radio, {size},''',f'''\t\t\tlx_os_lock();
			if (radio->answer == ANSWER_GONE) {{
				answer = ANSWER_GONE;
				lx_os_unlock();
				break;
			}}
			radio->expected_reply = {kind};
			radio->answer = ANSWER_NONE;
			lx_os_unlock();
			if ((skb = frame_new(radio, {size},''')
sub('answer = radio->answer;\n\tlx_os_unlock();','answer = radio->answer;\n\tradio->expected_reply = 0;\n\tlx_os_unlock();')
sub('error == ECONNREFUSED || error == ETIMEDOUT || error == EAUTH','error == ECONNREFUSED || error == ETIMEDOUT || error == ENOTSUP || error == EAUTH')
sub('''	radio->scan = 1;
	radio->frames = radio->others = radio->heard_count = radio->heard_lost = 0;
	began = lx_os_nanoseconds();''','''	/* Retain recent BSSIDs only across alternating band and full surveys.
	 * Fresh observations replace old RSSI even if the new signal is weaker. */
	began = lx_os_nanoseconds();
	bool broad = what != NULL && !quiet && name_length == 0 &&
	    (what->frequency_count == 0 || what->frequency_count >= 30);
	bool same = broad && radio->scan_finished != 0 &&
	    memcmp(what, &radio->last_scan, sizeof(*what)) == 0;
	if (same && radio->heard_count != 0 && began - radio->scan_finished < 2000000000ull) {
		kfree(request);
		return (0);
	}
	radio->scan_finished = 0;
	lx_os_lock();
	unsigned kept = 0;
	for (unsigned i = 0; what != NULL && name_length == 0 && i < radio->heard_count && kept < HEARD_MOST * 3 / 4; i++) {
		if (began - radio->heard[i].last < 30000000000ull) {
			if (kept != i) {
				radio->heard[kept] = radio->heard[i];
			}
			radio->heard[kept++].times = 0;
		}
	}
	radio->heard_count = kept;
	radio->scan = 1;
	radio->frames = radio->others = radio->heard_lost = 0;
	lx_os_unlock();''')
sub('if (signal > network->signal)', 'if (network->times == 1 || signal > network->signal)')
sub('''		say_heard(radio);''','''		if (broad && radio->scan == 2) {
			radio->last_scan = *what;
			radio->scan_finished = lx_os_nanoseconds();
		}
		say_heard(radio);''')
sub('''	if (on) {
		return (station_up(radio));''','''	if (on) {
		return (station_up(radio));''')
sub('''	station_down(radio);
	return (0);
}

static int
boundary_scan''','''	station_down(radio);
	radio->scan_finished = 0;
	radio->heard_count = 0;
	return (0);
}

static int
boundary_scan''')
sub('if (!seen && network->name_length', 'if (!seen && lx_os_nanoseconds() - network->last < 10000000000ull && network->name_length')
sub('''				station_scan(radio, name, name_length, false, NULL);''','''				int scan_error = station_scan(radio, name, name_length, false, NULL);
				if (scan_error != 0) {
					return (scan_error);
				}''')
sub('''		if (!target->found) {
			lx_tell("lx: THE NETWORK''','''		if (tried_count == 0 && !pick_target(radio, what, tried, tried_count)) {
			lx_tell("lx: THE NETWORK''')
sub('static int\nstation_scan(','''static unsigned
survey_dwell(unsigned requested, unsigned channels, bool joined)
{
	unsigned minimum = channels <= 4 ? 200 : joined ? 120 : 150;
	return requested > minimum ? requested : minimum;
}

static int
station_scan(''')
sub('''	if (what != NULL && what->dwell_ms != 0) {
		request->req.duration = what->dwell_ms;
	}''', '''	if (what != NULL) {
		request->req.duration = name_length == 0 ?
		    survey_dwell(what->dwell_ms, request->req.n_channels, radio->joined) : what->dwell_ms;
		if (quiet && name_length == 0 && request->req.duration < 150) {
			request->req.duration = 150;
		}
	}''')
sub('ret = radio->ops->hw_scan(hw, radio->vif, request);',r'''printf("mi8-wifi: scan channels=%u dwell=%u ms passive=%d linked=%d directed=%d\n",
	    (unsigned)request->req.n_channels, (unsigned)request->req.duration, quiet, radio->joined, name_length != 0);
	ret = radio->ops->hw_scan(hw, radio->vif, request);''')
sub('error = station_join(radio, what);',r'''lx_tell("mi8-wifi: join started, pinned=%d\n", !is_zero_ether_addr(what->bssid));
	error = station_join(radio, what);
	lx_tell("mi8-wifi: join finished, error=%d\n", error);''')
lx.write_text(s)
s=sta.read_text()
sub('static bool sta_on;', 'static bool reconnect_ready;\nstatic bool sta_on;')
sub('''			bzero(&join, sizeof(join));''','''			lck_mtx_lock(&sta_lock);
			if (error == 0 && sta_ops == ops && sta_on && !asked_leave && !asked_join &&
			    join.security == REDWOOD_STA_WPA2_PSK) {
				standing = join;
				reconnect_ready = true;
			}
			bzero(&join, sizeof(join));
			lck_mtx_unlock(&sta_lock);''')
sub('''		sta_ops = NULL;''','''		sta_ops = NULL;
		reconnect_ready = false;
		bzero(&standing, sizeof(standing));
		bzero(&fallback, sizeof(fallback));
		bzero(&asked_join_what, sizeof(asked_join_what));''')
sub('''	redwood_apple80211_event(REDWOOD_STA_LINK, error != 0 ? error : ECONNRESET);''','''	redwood_apple80211_event(REDWOOD_STA_LINK, error != 0 ? error : ECONNRESET);
	lck_mtx_lock(&sta_lock);
	if (sta_ops != NULL && sta_on && reconnect_ready && standing.ssid_length != 0 &&
	    !asked_power && !asked_leave && !asked_join) {
		reconnect_ready = false;
		asked_join_what = standing;
		asked_join = true;
		thread_wakeup((event_t)&sta_ops);
	}
	lck_mtx_unlock(&sta_lock);''')
sub('''	if (!on) {
		asked_scan''','''	if (!on) {
		reconnect_ready = false;
		bzero(&asked_join_what, sizeof(asked_join_what));
		bzero(&fallback, sizeof(fallback));
		asked_scan''')
sub('''	asked_leave = true;''','''	asked_leave = true;
	reconnect_ready = false;
	bzero(&standing, sizeof(standing));''')
sub('if (error == 0 && power_on && standing.ssid_length != 0 && !asked_join)', 'if (error == 0 && power_on && sta_on && !reconnect_ready && standing.ssid_length != 0 && !asked_join && !asked_leave)')
sta.write_text(s)
# Add per-band probe IEs and submit one hardware scan per band.
s=lx.read_text()
sub('static unsigned\nsurvey_dwell', '''static unsigned
probe_ies(const struct ieee80211_supported_band *band, uint8_t *out)
{
	uint8_t *at = out;
	int n = band->n_bitrates;

	/* 32 rates + 4 bytes of headers + HT (28) + VHT (14) fit in 80 bytes. */
	if (n <= 0 || n > 32) {
		return 0;
	}
	*at++ = 1;
	*at++ = (uint8_t)(n > 8 ? 8 : n);
	for (int i = 0; i < n; i++) {
		if (i == 8) {
			*at++ = 50;
			*at++ = (uint8_t)(n - 8);
		}
		*at++ = (uint8_t)(band->bitrates[i].bitrate / 5);
	}
	if (band->ht_cap.ht_supported) {
		uint16_t cap = band->ht_cap.cap;
		*at++ = 45;
		*at++ = 26;
		bzero(at, 26);
		at[0] = (uint8_t)cap;
		at[1] = (uint8_t)(cap >> 8);
		at[2] = (uint8_t)(band->ht_cap.ampdu_factor | band->ht_cap.ampdu_density << 2);
		memcpy(at + 3, &band->ht_cap.mcs, 16);
		at += 26;
	}
	if (band->band == NL80211_BAND_5GHZ && band->vht_cap.vht_supported) {
		*at++ = 191;
		*at++ = 12;
		for (unsigned i = 0; i < 4; i++) {
			at[i] = (uint8_t)(band->vht_cap.cap >> (8 * i));
		}
		memcpy(at + 4, &band->vht_cap.vht_mcs, 8);
		at += 12;
	}
	return (unsigned)(at - out);
}

static unsigned
survey_dwell''')
a=s.index('\tmutex_lock(&hw->wiphy->mtx);',s.index('bool broad ='))
b=s.index('\tkfree(request);',a)
chunk=s[a:b]
cache=chunk[chunk.index('\t\tif (broad'):chunk.index('\t\tsay_heard')]
chunk=chunk.replace(cache,'').replace('\t\tsay_heard(radio);\n','')
chunk=chunk.replace('began','segment_start')
s=s[:a]+'''	/* Channels were collected in band order. Keep a single result set and
	 * signal completion to wifid only after both firmware requests finish. */
	int remaining = request->req.n_channels;
	uint8_t ies[80];
	while (remaining > 0) {
		unsigned band = request->req.channels[0]->band;
		int count = 1;
		while (count < remaining && request->req.channels[count]->band == band) {
			count++;
		}
		request->req.n_channels = count;
		if (!quiet) {
			request->req.ie = ies;
			request->req.ie_len = probe_ies(hw->wiphy->bands[band], ies);
		}
		unsigned long long segment_start = lx_os_nanoseconds();
		radio->scan = 1;
		printf("mi8-wifi: band=%u probe_ie=%d\\\\n", band, request->req.ie_len);
'''+''.join('\t'+line for line in chunk.splitlines(True))+'''		if (ret != 0 || radio->scan != 2) {
			if (ret != 0) {
				radio->scan = 3;
			}
			break;
		}
		remaining -= count;
		for (int i = 0; i < remaining; i++) {
			request->req.channels[i] = request->req.channels[count + i];
		}
	}
	if (remaining == 0 && broad) {
		radio->last_scan = *what;
		radio->scan_finished = lx_os_nanoseconds();
	}
	unsigned fresh = 0;
	for (unsigned i = 0; i < radio->heard_count; i++) {
		fresh += radio->heard[i].times != 0;
	}
	printf("mi8-wifi: fresh=%u total=%u\\\\n", fresh, radio->heard_count);
	say_heard(radio);
'''+s[b:]
s=s.replace('int channels = 0, ret;', 'int channels = 0, ret = 0;')
lx.write_text(s)
apple=sta.with_name('redwood_apple80211.c')
s=apple.read_text()
a=s.index('\tcase 106: {')
b=s.index('\tcase 17:',a)
s=s[:a]+s[b:]
a=s.index('\tcase 19: {')
b=s.index('\t\t\tuint32_t version, radios, state[4];',a)
s=s[:a]+r'''	case 106: {
		/* CoreWiFi reads the signed threshold before there is a link. */
		struct {
			uint32_t version;
			int32_t minimum, maximum, threshold;
		} bounds = { 1, -90, -20, -80 };
		int result = give(request, &bounds, sizeof(bounds));
		printf("mi8-wifi: RSSI bounds -90/-20 threshold -80 result=%d\n", result);
		return result;
	}
	case 19: {
		struct {
'''+s[b:]
sub('!redwood_sta_present() || redwood_sta_powered()', 'redwood_sta_powered()')
sub('return redwood_sta_ask_power(asked.state[0] != 0);','''if (asked.state[0] && !redwood_sta_present()) {
			return 0; /* attach publishes the power event when channels exist */
		}
		return redwood_sta_ask_power(asked.state[0] != 0);''')
sub('result->rssi = (int16_t)clamp_rssi(bss->rssi);','''result->rssi = (int16_t)clamp_rssi(bss->rssi);
	result->noise_known = 1;
	result->noise = -95;
	result->snr = result->rssi > -95 ? result->rssi + 95 : 0;''')
sub('link.rssi = status == 1 ? clamp_rssi(state->bss.rssi) : 0;', '''link.rssi = status == 1 ? clamp_rssi(state->bss.rssi) : 0;
			link.noise = (uint16_t)-95;
			link.snr = status == 1 && link.rssi > -95 ? (uint16_t)(link.rssi + 95) : 0;''')
apple.write_text(s)
