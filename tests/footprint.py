"""Measure an EL0 process before and after touching a live array."""
from fixture import control, packet, query as query_request
import os, signal, subprocess as sp, tempfile
from pathlib import Path

source = """
io.println("hello")
io.println(CPU.invoke(246))
io.println(CPU.invoke(247))
io.println(CPU.invoke(248))
a=array.fill(65536,71)
io.println(CPU.invoke(246))
assert(a[65535]==71)
"""
with tempfile.TemporaryDirectory() as folder:
    disk=Path(folder)/'ram.raw'
    src=disk.with_suffix('.vir')
    app=disk.with_suffix('.bin')
    src.write_text(source)
    sp.run([os.getenv('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
    sp.run(['python3','tools/install.py',disk,'0',app],check=True)
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),
                  stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        def timeout(*_):
            raise TimeoutError('footprint test')
        signal.signal(signal.SIGALRM,timeout)
        signal.alarm(60)
        try:
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            for _ in range(3):
                vm.stdin.write(control('0'))
                vm.stdin.flush()
                assert vm.stdout.readline().strip()==b'hello'
                private,image,gc,grown=[int(vm.stdout.readline()) for i in range(4)]
                print('KiB private/image/GC subset/private after array:',private*4,image*4,gc*4,grown*4,flush=True)
                assert 4<private<64 and 0<gc<private<grown
                assert image==1+(app.stat().st_size+4095)//4096
                assert vm.stdout.readline().strip()==b'app exited'
        finally:
            signal.alarm(0)
            vm.terminate()
