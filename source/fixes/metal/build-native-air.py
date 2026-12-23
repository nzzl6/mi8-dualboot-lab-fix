from pathlib import Path
import os, shlex, subprocess, re
out = Path.cwd()
air = out / 'air-mi8'
build = Path(os.environ['HAKIOS']) / 'xnu-deps/build/mesa/build-softpipe-freedreno'
commands = subprocess.check_output(['ninja','-t','commands','src/compiler/air/libair.a'], cwd=build,text=True)
cc = shlex.split(next(line for line in commands.splitlines() if line.endswith('/air_bitcode.c')))
flags = cc[:cc.index('-MD')]
objects = []
for name in re.findall(r"'(air_\w+\.c)'", (air/'meson.build').read_text().split('libair = static_library')[0]):
    obj = air/(name+'.o')
    subprocess.run(flags+['-c',str(air/name),'-o',str(obj)],cwd=build,check=True)
    objects.append(obj)
assert len(objects) == 8
subprocess.run(['llvm-ar','--format=darwin','rcs',air/'libair.a',*objects],check=True)
