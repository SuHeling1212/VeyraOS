"""Exercise the boot binding and one-incarnation grants on real EL0 tasks."""
from fixture import control, packet, query as query_request
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError("init stalled")

def expect(*lines):
    for line in lines:
        got = vm.stdout.readline().strip()
        assert got == line.encode(), (got, line)

def command(keys, *lines):
    vm.stdin.write(control(keys))
    vm.stdin.flush()
    expect(*lines)

def install(index, code):
    source = disk.with_suffix('.vir')
    app = disk.with_suffix('.bin')
    source.write_text(code)
    sp.run([os.environ.get('VIRELC','../repo/virelc'), '--target', 'arm64-el0',
            source, '-o', app], check=True)
    sp.run(['python3','tools/install.py',disk,str(index),app],check=True)

signal.signal(signal.SIGALRM, timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk = Path(tmp)/'disk.raw'
    env = dict(os.environ, VEYRA_DISK=str(disk))
    install(3, """
assert(CPU.invoke(102)==0)
io.println(33)
io.println(CPU.invoke(97))
CPU.invoke(3)
if CPU.invoke(101)>0 { assert(CPU.invoke(111)==1); io.println(31) }
else { io.println(30) }
""")
    install(1, 'assert(CPU.invoke(102)==0); io.println(11)')
    install(2, 'io.println(22)')
    try:
        sp.run(['./build.sh'],env=dict(env, VEYRA_INIT_SLOT='3', VEYRA_INIT_GRANTS='1', VEYRA_INIT_FOREGROUND='1'),check=True)
        for replaced in (False, True):
            if replaced:
                install(3, 'io.println(99)')
            with sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
                try:
                    signal.alarm(40)
                    for line in vm.stdout:
                        if b'K15 recovery' in line: break
                    if replaced:
                        expect('init unavailable')
                        command('s3','no job')
                        command('3','99','app exited')
                    else:
                        expect('init started','33','1')
                        command('','detached')
                        for key in 'UWQLAT':
                            command(key,'app rejected')
                        command('i3x','queued','11','app exited','31','app exited')
                        command('3','33','0')
                        command('i3x','queued','30','app exited')
                finally:
                    signal.alarm(0)
                    vm.terminate()
    finally:
        sp.run(['./build.sh'],check=True)
    print('EL0 init, explicit grant, no inherited authority, slot replacement OK')
