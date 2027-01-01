"""Verify all three terminal regions over PL011 under load, then cold restart."""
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
                exchange(b'\x1d2\x1d0',b'probe')
                exchange(b'\x1de01',b'updated')
                exchange(b'\x1df0',b'attached')
                exchange(b'',b'restored' if attempt else b'created')
                exchange(b'',b'input')
                exchange(b'A','\x1b[1;1H你好𝄞\x1b[1;58H工程.文本.笔记\x1b[17;1Hreplyapp exited'.encode())
                exchange(b'\x1dk2',b'killed')
            finally:
                signal.alarm(0)
                vm.terminate()
    print("foreground, three-region frame, child terminal, preemption and restart OK")
