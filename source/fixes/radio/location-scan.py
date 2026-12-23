"""Provide root-only location scan access without replacing pending Wi-Fi work."""
from pathlib import Path
import sys
p=Path(sys.argv[1])
s=p.read_text()
def before(anchor, addition):
    global s
    if s.count(anchor)!=1: raise ValueError(anchor)
    s=s.replace(anchor,addition+anchor)
before('#include <sys/proc.h>', '#include <sys/kauth.h>\n')
before('static unsigned result_next;', 'extern int redwood_sta_ask_location_scan(void);\n')
before('static unsigned result_next;', 'static uint64_t mi8_scan_done;\n')
before('\t\tpost(EVENT_SCAN_DONE, NULL, 0);', '''        lck_mtx_lock(&apple80211_lock);
        mi8_scan_done = status == 0 ? mach_absolute_time() : 0;
        lck_mtx_unlock(&apple80211_lock);
''')
before('\tcase 11: {', r'''	case 0x4d38: { /* read-only, no SSID or information elements */
        struct { uint8_t mac[6]; int16_t dbm; uint32_t age; } out = {0};
        if (kauth_cred_getuid(kauth_cred_get()) != 0) return EPERM;
        if (request->req_val < 0 || request->req_val >= 128 ||
            request->req_len != sizeof(out)) return EINVAL;
        lck_mtx_lock(&apple80211_lock);
        uint64_t done = mi8_scan_done;
        lck_mtx_unlock(&apple80211_lock);
        if (!done) return EAGAIN;
        uint64_t ns = 0;
        absolutetime_to_nanoseconds(mach_absolute_time()-done, &ns);
        if (ns > 60000000000ULL) return EAGAIN;
        struct redwood_sta_bss *b = kalloc_data(sizeof(*b), Z_WAITOK | Z_ZERO);
        if (!b) return ENOMEM;
        bool found = redwood_sta_heard((unsigned)request->req_val,b);
        if (found && b->ssid_length && b->ssid_length <= sizeof(b->ssid) &&
            b->ssid[0] && !(b->bssid[0] & 3) && b->age_ms <= 60000 &&
            !(b->ssid_length >= 6 && memcmp(b->ssid+b->ssid_length-6,"_nomap",6)==0)) {
            memcpy(out.mac,b->bssid,6);
            out.dbm=b->rssi;
            out.age=b->age_ms+(uint32_t)(ns/1000000);
        }
        kfree_data(b,sizeof(*b));
        return found ? give(request,&out,sizeof(out)) : ENOENT;
    }
    case 0x4d39: { /* passive survey, only when the station is idle */
        if (kauth_cred_getuid(kauth_cred_get()) != 0) return EPERM;
        if (request->req_val || request->req_len) return EINVAL;
        return redwood_sta_ask_location_scan();
    }
''')
sta = p.with_name('redwood_sta.c')
station = sta.read_text()
anchor = 'int\nredwood_sta_ask_scan(const struct redwood_sta_scan *what)'
if station.count(anchor) != 1:
    raise ValueError(anchor)
addition = '''int redwood_sta_ask_location_scan(void);

int
redwood_sta_ask_location_scan(void)
{
    lck_mtx_lock(&sta_lock);
    if (sta_ops == NULL || !sta_on || sta_calls ||
        asked_power || asked_scan || asked_join || asked_leave) {
        lck_mtx_unlock(&sta_lock);
        return EBUSY;
    }
    bzero(&asked_scan_what, sizeof(asked_scan_what));
    asked_scan_what.passive = true;
    asked_scan_what.dwell_ms = 25;
    asked_scan = true;
    lck_mtx_unlock(&sta_lock);
    thread_wakeup((event_t)&sta_ops);
    return 0;
}

'''
p.write_text(s)
sta.write_text(station.replace(anchor, addition + anchor))

