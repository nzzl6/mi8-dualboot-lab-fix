"""Build the real join selectors on a copy of the paired Mi8Build inputs."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

base = Path(__file__).resolve().parents[1]
src = Path(os.environ.get('DIPPER_PROJECT_ROOT', str(Path.home() / 'dipper-xnu'))) / 'work/hackios'
fix = base / 'source/fixes/radio'
bsd = Path('xnu-src/xnu-8796.121.2/bsd/dev')
lx = Path('wifi/lx/src')
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    for rel in [bsd/'redwood_apple80211.c', bsd/'redwood_sta.c', lx/'lx_80211.c',
                lx/'lx_wpa.c', lx/'lx_wpa.h']:
        (root/rel).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src/rel, root/rel)
    for script in ['overlay.py', 'tkip/tkip.py', 'tkip/pure-tkip.py',
                   'tkip/tkip-cap.py', 'wep.py']:
        subprocess.run(['python3', fix/script, root], check=True)
    a = (root/bsd/'redwood_apple80211.c').read_text()
    start = a.index('if ((asked->key_cipher == 1')
    end = a.index('lck_mtx_lock', start)
    join = a[start:end]
    s = (root/lx/'lx_80211.c').read_text()
    assert 'mi8-wifi: static WEP key installed' in s
    assert 'wep && !obstacle' in s
    assert 'pairwise_cipher = ccmp ? 4 : 2;' in s
    assert 'it requires protected management frames' in s
    assert 'if (!radio->mi8_wep) {' in s
    code = r'''
#include <stdint.h>
#include <assert.h>
#include <errno.h>
#include <string.h>
enum { REDWOOD_STA_OPEN, REDWOOD_STA_WPA2_PSK, MI8_STATIC_WEP };
enum { CIPHER_PMK=6, CIPHER_PASSPHRASE=10 };
struct request { unsigned key_cipher,key_length,key_index,auth_upper; uint8_t key[64]; };
struct result { int security; uint8_t pmk[32],passphrase[64],passphrase_length; };
static int select_join(struct request *asked,struct result *what) {
    int error=0;
''' + join + r'''
out: return error;
}
int main(void) {
    struct result w={0};
    for(unsigned kind=1;kind<=2;kind++) {
        for(unsigned n=1;n<=64;n++) {
            struct request r={kind,n,3,0,{1}};
            int valid=(kind==1 && n==5)||(kind==2 && n==13);
            assert((select_join(&r,&w)==0)==valid);
            if(valid) {
                assert(w.security==MI8_STATIC_WEP && w.pmk[0]==3);
                assert(w.passphrase_length==n && w.passphrase[0]==1);
                r.key_index=4; assert(select_join(&r,&w)==ENOTSUP);
                r.key_index=0; r.auth_upper=1; assert(select_join(&r,&w)==ENOTSUP);
            }
        }
    }
    struct request r={10,13,0,0,{0}};
    assert(!select_join(&r,&w) && w.security==REDWOOD_STA_WPA2_PSK);
    r.key_cipher=6;r.key_length=32;
    assert(!select_join(&r,&w) && w.security==REDWOOD_STA_WPA2_PSK);
}
'''
    subprocess.run(['cc','-std=c11','-Wall','-Werror','-x','c','-','-o',root/'check'],
                   input=code,text=True,check=True)
    subprocess.run([root/'check'],check=True)
    print('PASS radio overlays, WEP lengths, index, mode and WPA2 dispatch')
