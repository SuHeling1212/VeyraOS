"""Verify all three terminal regions over PL011 under load, then cold restart."""
from fixture import control, packet, query as query_request
from pathlib import Path
import os, signal, subprocess as sp, tempfile

def timeout(*_):
    raise TimeoutError('UI contract stalled')

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    src=disk.with_suffix('.vir')
    app=src.with_suffix('.bin')
    child="""
assert(CPU.invoke(62001)==1)
assert(CPU.invoke(28)==65)
data=string.encode("reply")
Shared.store(512,#data)
for (i=0;i<#data;i++) { Shared.store(513+i,data[i]) }
assert(CPU.invoke(26)==1)
"""
    for index,code in enumerate([Path('tests/interface.vir').read_text(),child,'while true {}']):
        src.write_text(code)
        sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
        sp.run(['python3','tools/install.py',disk,str(index),app],check=True)
    for attempt in range(2):
        with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),
                      stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            def exchange(data,expected):
                vm.stdin.write(data)
                vm.stdin.flush()
                got=vm.stdout.readline().strip()
                assert got==expected,(got,expected)
            try:
                signal.alarm(45)
                for line in vm.stdout:
                    if b'K15 recovery' in line: break
                exchange(control('2')+control('0'),b'probe')
                exchange(control(b'e01'),b'updated')
                exchange(control(b'f0'),b'attached')
                exchange(b'',b'restored' if attempt else b'created')
                exchange(b'',b'input')
                exchange(b'A','\x1b[1;1H你好𝄞\x1b[1;58H工程.文本.笔记\x1b[17;1Hreplyapp exited'.encode())
                exchange(control(b'k2'),b'killed')
            finally:
                signal.alarm(0)
                vm.terminate()
    print("foreground, three-region frame, child terminal, preemption and restart OK")

    # Bind a name to the exact installation. Reusing the same name or
    # executing with the wrong installation must not start a job.
    import struct
    src.write_text('io.println(6*7)')
    sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
    sp.run(['python3','tools/install.py',disk,'3',app],check=True)
    with disk.open('rb') as image:
        image.seek(4096*(128+3*513)+16)
        installation=struct.unpack('<Q',image.read(8))[0]
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),
                  stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(45)
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            def command(line):
                vm.stdin.write(query_request(line))
                vm.stdin.flush()
                reply=vm.stdout.readline().strip()
                print(line,reply,flush=True)
                return reply
            assert int(command(f'install demo 3 {installation}'))>0
            assert command('.classes.rootType').startswith(b'Class . #')
            assert command('field base')==b''
            assert command('.classes.Terminal')==b'object unavailable'
            assert command('.classes.Process').startswith(b'Class Process #')
            assert command('field base')==b'Execution'
            assert command('.applications.demo').startswith(b'Application demo #')
            assert command('field executionState')==b'defined'
            assert command('field active')==b'false'
            assert command('.classes.ImageRef').startswith(b'Class ImageRef #')
            assert command('field base')==b'Binary'
            assert command('.applications.demo.code').startswith(b'ImageRef code #')
            image=app.read_bytes()
            assert int(command('field size'))==len(image)
            assert command('field architecture')==b'aarch64'
            assert command('field abi')==b'VPA1'
            assert command('field pinned')==b'true'
            assert command('bytes 0 32')==image[:32].hex().encode()
            assert command('bytes 4090 24')==image[4090:4114].hex().encode()
            assert command(f'bytes {len(image)-7} 7')==image[-7:].hex().encode()
            assert command(f'bytes {len(image)} 1')==b'image range or stale installation'
            assert command(f'install demo 3 {installation}')==b'0'
            assert int(command(f'install stale 3 {installation+1}'))>0
            assert command('.applications.stale.code').startswith(b'ImageRef code #')
            assert command('field available')==b'false'
            assert command('bytes 0 1')==b'image range or stale installation'
            assert command('run stale')==b'launch failed'
            ids=set()
            for turn in range(2):
                ids.add(int(command('run demo')))
                assert vm.stdout.readline().strip()==b'42'
                assert vm.stdout.readline().strip()==b'app exited'
                assert command('status')==b'1'
            assert len(ids)==2
            print("named launch, stale image rejection, result and process IDs OK")
        finally:
            signal.alarm(0)
            vm.terminate()
