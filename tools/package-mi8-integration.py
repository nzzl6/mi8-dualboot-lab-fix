from pathlib import Path
import hashlib,struct,shutil,tempfile,subprocess,plistlib
import os,sys,json,secrets
if not __debug__: raise SystemExit('Assertions required')
project=Path(__file__).resolve().parents[1]
out=Path(sys.argv[1]).resolve()
assert out.parent==project/'local/runs'
lab=out.parent/'20261220-gnss-spi3'
runs=out.parent
dt=runs/'20261220-settings-camregister'
def verified(path,digest):
    data=path.read_bytes()
    assert hashlib.sha256(data).hexdigest()==digest,path
    return data
verified(dt/'boot-dipper-camera-dt2.img','da5c28737f39a02abcd277a123c8db3e603c49a8ce4719bb292e21474e6f74d2')
raw=verified(dt/'payload-dt2.bin','f11f5aee231b94336bff234a66574991f6185244882c2eaae7caac59425c0c02')
assert raw[:4]==b'XNUP' and len(raw)==8+struct.unpack_from('<I',raw,4)[0]
pos=8
items={}
while pos<len(raw):
    name,n,res=struct.unpack_from('<16sII',raw,pos)
    pos+=24
    key=name.rstrip(b'\0').decode()
    if not key: break
    assert not res and key not in items
    items[key]=raw[pos:pos+n]
    pos+=(n+15)&~15
assert pos==len(raw) and set(items)=={'kernel','ramdisk','boot','cmdline','usb'}
native_metal = os.environ.get('MI8_NATIVE_METAL') == '1'
metal_probe = os.environ.get('MI8_METAL_PROBE') == '1'
webgl_probe = os.environ.get('MI8_WEBGL_PROBE') == '1'
if webgl_probe and not native_metal:
    raise SystemExit('MI8_WEBGL_PROBE requires MI8_NATIVE_METAL=1')
if native_metal and metal_probe:
    raise SystemExit('Choose one Metal implementation')
args=items['cmdline'].rstrip(b'\0').decode().split()
usb_mode = os.environ.get('MI8_USB_MODE', '0')
usb_probe = os.environ.get('MI8_USB_PROBE') == '1'
if usb_probe and usb_mode != '0':
    raise ValueError('USB probe requires loader ownership')
if usb_probe:
    args.append('mi8usb_probe=1')
if usb_mode not in ('0', '3'):
    raise ValueError('MI8_USB_MODE')
if usb_mode != '0':
    args = [v for v in args if not v.startswith(('usb=', 'usbfree='))]
    args.append('usb=' + usb_mode)
if native_metal:
    from mi8_scanout import framebuffer_mode, composition_args
    settings = {'metal_all': '0' if webgl_probe else '1', 'fb_native': framebuffer_mode()}
    if webgl_probe:
        settings['metal_webgl'] = '1'
    args = [arg for arg in args if arg.split('=', 1)[0] not in settings]
    args.extend(f'{key}={value}' for key, value in settings.items())
    args = composition_args(args)
for flag in ['var_apfs=1','var_store=0','ufs_write=1','root_apfs=ufs_darwin','mi8cam_dt=1','mi8_camera_stage=7']:
    assert [v for v in args if v.split('=')[0]==flag.split('=')[0]]==[flag],flag
assert not any(v.startswith('mi8_gnss_stage=') for v in args)
for key in ['mi8_gnss_stage','wifi_quiet','mi8_camera_keep_raw','mi8_camera_multicam','af_fast']:
    args=[v for v in args if v.split('=')[0]!=key]
    args.append(key+('=3' if key=='mi8_gnss_stage' else '=1'))
# DT2 contains the date of its original build. Refresh it for each RAM package.
from time import time
epoch=[v for v in args if v.startswith('epoch=')]
assert len(epoch)==1 and epoch[0][6:].isdigit()
args[args.index(epoch[0])]=f'epoch={int(time())}'
if usb_mode != '0' or usb_probe:
    # Dipper EFI has 608 bytes including UART, timer, UFS, battery and usbfree.
    # Leave out optional camera tuning for these USB-only RAM probes.
    args = [v for v in args if v.split('=')[0] not in {
        'mi8_camera_checkpoint_ms', 'mi8_camera_keep_raw', 'mi8_camera_multicam', 'af_fast'}]
    assert len(' '.join(args).encode()) <= 471
items['cmdline']=' '.join(args).encode()+b'\0'
assert len(items['cmdline'])<=1023
work=Path(os.environ.get('DIPPER_PROJECT_ROOT',str(Path.home()/'dipper-xnu'))) / 'work'
klog=(out/'kernel-build.log').read_text()
assert 'APFS, shutdown and microphone checks passed.' in klog
kd=Path(klog.splitlines()[0].removeprefix('Working directory: '))
assert kd.parent==work/'runs' and kd.name.startswith('dipper-var-kernel.')
items['kernel']=(kd/'kernel').read_bytes()
if usb_mode != '0' or usb_probe:
    assert b'mi8usb: power' in items['kernel'] and b'mi8pd' not in items['kernel']
if native_metal:
    assert b'mi8gpu: gpu:  [%u] %08x\n\0' in items['kernel'], 'Native Metal diagnostic kernel required'
for key in [b'dipper-sheng-ufs: slot', b'IMX363 rear wide', b'S5K3T1 front', b'S5K3M3 rear tele', b'mi8_gnss_stage']:
    assert key in items['kernel'],key
verified(lab/'gps27.img','ff595e27331fb25391789e417431ba5a8ab92a0a19eefb5f99f723d924198bd2')
with tempfile.TemporaryDirectory(dir=work/'runs') as tmp:
    root=Path(tmp)/'root'
    shutil.copytree(work/'runs/gnss-direct.0sP0Ic90',root,symlinks=True)
    for name in ['mi8-gnss-launch','mi8-gnss','mi8-gnss-linuxkit']:
        base=runs/'20261220-gnss-stage2/runtime' if name.endswith('linuxkit') else out/'pipeline'
        shutil.copyfile(base/name,root/'bin'/name)
        (root/'bin'/name).chmod(0o755)
    shutil.copy2(lab/'usb-ps',root/'bin/usb-ps')
    (root/'bin/usb-ps').chmod(0o755)
    ui=out/'pipeline/location-ui.dylib'
    print('location-ui',hashlib.sha256(ui.read_bytes()).hexdigest())
    shutil.copy2(ui,root/'lib/libmi8-location-ui.dylib')
    conf=root/'etc/inject.conf'
    config=conf.read_text().rstrip()+'\n/redwood/lib/libmi8-location-ui.dylib Preferences\n'
    config+='/redwood/lib/libmi8-camera-jpeg.dylib Camera\n'
    assert config.count('m8heading.dylib Compass')==1 and config.count('libmi8-camera-jpeg.dylib Camera')==1
    if metal_probe:
        config+='/redwood/lib/map45.dylib Maps\n'
        inputs=json.loads((lab/'gps45/report.json').read_text())['inputs']
        shader=lab/'gpu-reference-shaders/System/Library/PrivateFrameworks/VectorKit.framework/default.metallib'
        (root/'lib/VectorKit.metallib').write_bytes(verified(shader,'01a596ec19fb6ee820d0171e56d2ff85056455826957610706ad6273379c564e'))
        for src,dst in [('RedwoodMetal','lib/RedwoodMetal.bundle/RedwoodMetal'),
                        ('libredwoodair.dylib','lib/libredwoodair.dylib'),
                        ('map45.dylib','lib/map45.dylib'),('metal45','bin/metal35')]:
            (root/dst).write_bytes(verified(lab/'gps45'/src,inputs['gps45/'+src]))
            (root/dst).chmod(0o755)
    if native_metal:
        config += '/redwood/lib/map50.dylib Maps\n'
        shader = lab/'gpu-reference-shaders/System/Library/PrivateFrameworks/VectorKit.framework/default.metallib'
        (root/'lib/VectorKit.metallib').write_bytes(verified(shader, '01a596ec19fb6ee820d0171e56d2ff85056455826957610706ad6273379c564e'))
        shutil.copy2(lab/'gps50/map50.dylib', root/'lib/map50.dylib')
        bundle = root/'lib/RedwoodMetal.bundle'
        plist = bundle/'Info.plist'
        executable = bundle/'RedwoodMetal'
        assert not any(path.is_symlink() for path in (bundle, plist, executable))
        info = plistlib.loads(plist.read_bytes())
        assert info['CFBundleExecutable'] == executable.name
        info['NSPrincipalClass'] = 'HakiosMetalDevice'
        plist.write_bytes(plistlib.dumps(info))
        shutil.copy2(out/'HakiosMetal', executable)
        executable.chmod(0o755)
    if webgl_probe:
        shutil.copy2(out/'mi8-webgl.dylib', root/'lib/mi8-webgl.dylib')
        config += '/redwood/lib/mi8-webgl.dylib com.apple.WebKit.GPU\n'
    assert len(config.encode())<=512
    conf.write_text(config)
    rc=root/'etc/rc' 
    rc.write_text(rc.read_text().replace('/redwood/bin/mi8-gnss-launch &',
        '/redwood/bin/usb-ps &'))
    # The adapter is rebuilt from our current source for every integration run.
    # Its build log records the digest of the signed output.
    heading_digest, heading_path = (out/'compass.log').read_text().strip().split(maxsplit=1)
    assert Path(heading_path).resolve() == out/'m8heading.dylib'
    for name,digest in {
        'libredwood-media.dylib':'24674fc4ee885abf0333c62b1436c73fe62ac3a81e737ea616e9ec302bf50a48',
        'libmi8-camera-jpeg.dylib':'24dec75dfa0c9a42853cc77323835ddf5f02f2cc6fa40d8eb7553429efcbca49',
        'm8heading.dylib':heading_digest
    }.items():
        verified(out/name,digest)
        shutil.copyfile(out/name,root/'lib'/name)
        (root/'lib'/name).chmod(0o755)
    init=runs/'20261220-app-install/cand2-nostage/init'
    verified(init,'573cf4acd2a79c00b66a7e5c649f3be6cc6a8d900579a1eb89e4e3a1f64b2eda')
    shutil.copyfile(init,root/'sbin/init')
    (root/'sbin/init').chmod(0o755)
    probe=runs/'20261220-camera-runtime-probe/camprobe'
    verified(probe,'120f12b5ff3c109116efa87b9206b8eada020de62b83a2de1a68ec7ab8129def')
    shutil.copyfile(probe,root/'bin/camprobe')
    (root/'bin/camprobe').chmod(0o755)
    jobs=root/'LaunchDaemons'
    if webgl_probe:
        shutil.copy2(out/'webgl-probe', root/'bin/webgl-probe')
        (root/'bin/webgl-probe').chmod(0o755)
        shutil.copyfile(project/'source/fixes/webgl/probe.html', root/'bin/webgl-probe.html')
        webjob = dict(Label='com.mi8.webgl-probe', RunAtLoad=True, UserName='mobile',
                      ProgramArguments=['/redwood/bin/webgl-probe'], StandardErrorPath='/dev/console')
        (jobs/'com.mi8.webgl-probe.plist').write_bytes(plistlib.dumps(webjob))
    lock=work/'hackios/ios165/rootfs/System/Library/LaunchDaemons/com.apple.mobile.lockdown.plist'
    task=plistlib.loads(lock.read_bytes())
    assert task['Label']=='com.apple.mobile.lockdown' and task['RunAtLoad'] and task['ProgramArguments'][0].endswith('/lockdownd')
    assert not (jobs/lock.name).exists()
    shutil.copyfile(lock,jobs/lock.name)
    print('lockdown',hashlib.sha256(lock.read_bytes()).hexdigest())
    if usb_mode != '0' or usb_probe:
        toolchain = Path(os.environ['THEOS'])
        cc = toolchain/'toolchain/linux/iphone/bin'
        status = root/'bin/mi8-usb-status'
        subprocess.run([cc/'clang', '-target', 'arm64-apple-ios16.0', '-isysroot',
                        toolchain/'sdks/iPhoneOS16.5.sdk', '-Wall', '-Werror', '-O2',
                        project/'source/fixes/usb/status.c', '-o', status], check=True)
        subprocess.run([cc/'ldid', '-S', status], check=True)
        status.chmod(0o755)
        monitor = dict(Label='com.mi8.usb-status', RunAtLoad=True, StandardErrorPath='/dev/console',
                       ProgramArguments=['/redwood/bin/mi8-usb-status'])
        (jobs/'com.mi8.usb-status.plist').write_bytes(plistlib.dumps(monitor))
    if usb_mode == '3':
        shutil.copyfile(out/'usbmux', root/'bin/usbmux')
        (root/'bin/usbmux').chmod(0o755)
        ref = project.parent/'res/hakios-alioth/devices/redmi-k40/overlays/userland'
        job_mux = plistlib.loads((ref/'com.hakios.usbmux.plist').read_bytes())
        assert job_mux['ProgramArguments'] == ['/redwood/bin/usbmux']
        (jobs/'com.hakios.usbmux.plist').write_bytes(plistlib.dumps(job_mux))
    if os.environ.get('MI8_CARPLAY') == '1':
        carkit = lock.with_name('com.apple.carkitd.plist')
        stock_carkit = plistlib.loads(verified(carkit, '211a55fe5029bd49334201c57b4b2ebf9cb128bd94449dddd72afaddbb8be7cd'))
        carkit_path = jobs/carkit.name
        carkit_job = plistlib.loads(carkit_path.read_bytes())
        assert carkit_job['Label'] == stock_carkit['Label'] == 'com.apple.carkitd'
        notification_group = 'com.apple.notifyd.matching'
        attached = 'com.apple.carkit.carplay-attached'
        carkit_job.setdefault('LaunchEvents', {}).setdefault(notification_group, {})[attached] = (
            stock_carkit['LaunchEvents'][notification_group][attached]
        )
        carkit_path.write_bytes(plistlib.dumps(carkit_job))
        accessory = lock.with_name('com.apple.accessoryd.plist')
        data = verified(accessory, '97a3de5369c88c615e15e5746f479ae28f48c31837b6f91f984139f06b1b966e')
        accessory_job = plistlib.loads(data)
        assert accessory_job['Label'] == 'com.apple.accessoryd'
        assert 'com.apple.carpd.xpc' in accessory_job['MachServices']
        legacy_job = plistlib.loads((jobs/'com.apple.iap2d.plist').read_bytes())
        assert legacy_job.get('Disabled') is True
        with (jobs/accessory.name).open('xb') as stream:
            stream.write(data)
        p2p = lock.with_name('com.apple.wifip2pd.plist')
        data = verified(p2p, '6d02e9b23bd7744a7290093e51a0cb7a3bd3626f3c4a988691072a226e0fc9cb')
        p2p_job = plistlib.loads(data)
        assert p2p_job['Label'] == 'com.apple.wifip2pd'
        assert 'com.apple.wifip2pd' in p2p_job['MachServices']
        if os.environ.get('MI8_CARPLAY_DIAG') == '1':
            p2p_job['StandardOutPath'] = '/dev/console'
            p2p_job['StandardErrorPath'] = '/dev/console'
            p2p_job.setdefault('EnvironmentVariables', {})['OS_ACTIVITY_DT_MODE'] = 'YES'
            data = plistlib.dumps(p2p_job)
            inventory = root/'bin/mi8-p2p-inventory'
            shutil.copy2(out/'mi8-p2p-inventory', inventory)
            inventory.chmod(0o755)
            job = dict(Label='com.mi8.p2p-inventory', RunAtLoad=True, UserName='root',
                       ProgramArguments=['/redwood/bin/mi8-p2p-inventory'],
                       StandardOutPath='/dev/console', StandardErrorPath='/dev/console')
            (jobs/'com.mi8.p2p-inventory.plist').write_bytes(plistlib.dumps(job))
        with (jobs/p2p.name).open('xb') as stream:
            stream.write(data)
    job=plistlib.loads((jobs/'com.redwood.demo.plist').read_bytes())
    if metal_probe:
        probejob=dict(job,Label='com.mi8.metalprobe',ProgramArguments=['/redwood/bin/metal35'],UserName='mobile')
        (jobs/'com.mi8.metalprobe.plist').write_bytes(plistlib.dumps(probejob))
    assert 'mi8-gnss-launch' not in rc.read_text()
    gnss=plistlib.loads((project/'source/fixes/gnss/gnss-launch.plist').read_bytes())
    gnss.update(RunAtLoad=True,EnvironmentVariables={'MI8_GNSS_DELAY_START':'1'})
    if os.environ.get('MI8_NETWORK_LOCATION')=='1':
        gnss['EnvironmentVariables']['MI8_NETWORK_LOCATION']='1'
        net=dict(Label='com.mi8.networklocation',RunAtLoad=True,KeepAlive=True,ThrottleInterval=10,UserName='root',
                 ProgramArguments=['/redwood/bin/mi8-gnss','--network'],
                 StandardOutPath='/dev/console',StandardErrorPath='/dev/console')
        (jobs/'com.mi8.networklocation.plist').write_bytes(plistlib.dumps(net))
    (jobs/'com.mi8.gnss.plist').write_bytes(plistlib.dumps(gnss))
    if (out/'verify-apfs-boot').is_file():
        shutil.copyfile(out/'verify-apfs-boot',root/'bin/verify-apfs-boot')
        (root/'bin/verify-apfs-boot').chmod(0o755)
        ufs=dict(job,Label='com.mi8.ufs-test',ProgramArguments=['/redwood/bin/verify-apfs-boot',secrets.token_hex(16)],UserName='root')
        (jobs/'com.mi8.ufs-test.plist').write_bytes(plistlib.dumps(ufs))
    assert not (root/'share/replay.nmea').exists()
    (out/'inject.conf').write_text(config)
    job.update(Label='com.redwood.camprobe'  ,ProgramArguments=['/redwood/bin/camprobe'],StandardOutPath='/dev/console',StandardErrorPath='/dev/console')
    (jobs/'com.redwood.camprobe.plist').write_bytes(plistlib.dumps(job))
    subprocess.run(['python3','mkapfs.py','-z','--plain','fw','-o',out/'integrated.apfs',f'redwood={root}'],cwd=work/'hackios/tools/apfs',check=True)
items['ramdisk']=(out/'integrated.apfs').read_bytes()
body=bytearray()
for key,data in items.items():
    body+=struct.pack('<16sII',key.encode(),len(data),0)+data+bytes(-len(data)%16)
body+=bytes(24)
assert len(body)+8 < 0x3f00000
with (out/'integrated.bin').open('xb') as stream:
    stream.write(struct.pack('<4sI',b'XNUP',len(body))+body)
print(len(body)+8, len(items['cmdline']))
(out/'manifest.json').write_text(json.dumps({k:hashlib.sha256(v).hexdigest() for k,v in items.items()},indent=2))
