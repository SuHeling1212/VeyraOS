"""Drive the EL0 workbench through the real QEMU UART and reboot the same disk."""
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError('terminal stalled')

def until(token):
    data=bytearray()
    signal.alarm(20)
    while not data.endswith(token):
        b=vm.stdout.read(1)
        assert b and not data.endswith((b'panic',b'app rejected',b'Virel trap')),bytes(data[-240:])
        data.extend(b)
    signal.alarm(0)
    return data.decode()

def send(data):
    vm.stdin.write(data)
    vm.stdin.flush()

def keys(text):
    send(text.encode())
    for _ in text:
        panel=until(b'\x1b[?25h')
    return panel

def boot(restored):
    global vm
    with sp.Popen(['./run.sh'],stdin=sp.PIPE,stdout=sp.PIPE,env=dict(os.environ,VEYRA_DISK=str(disk))) as vm:
        try:
            until(b'K15 recovery')
            send(b'\x1df0')
            start=until(b'\x1b[?25h')
            assert 'OBJECTS' in start and 'TERMINAL' in start and 'VEYRA  local' in start
            if restored:
                assert '笔记' in start
                panel=keys('open 笔记\r')
                assert '你好!' in panel,panel
                assert 'count 1' in keys('\tinfo\r')
            else:
                assert 'Opened 笔记' in keys('new 笔记\r')
                keys('你!')
                send(b'\x1b[D')
                until(b'\x1b[?25h')
                assert '你好!' in keys('好')
                assert 'Save changes first' in keys('\tnew B\r')
                assert 'Saved 笔记' in keys('\x13')
                assert 'count 1' in keys('bump\r')
                send(b'\x1d')
                until(b'detached')
                send(b'\x1df0')
                until(b'attached')
                assert 'Opened B' in keys('new B\r')
                keys('abcdef\x7f\rABC')
                assert 'Saved B' in keys('\x13')
                send(b'\x1b[A')
                until(b'\x1b[?25h')
                assert 'abcXde' in keys('X')
                assert 'abcde' in keys('\x1a')
                keys('\x14')
                send(b'\x1b[A')
                until(b'\x1b[?25h')
                assert '你好!' in keys('\r')
                keys('\t')
            keys('quit')
            send(b'\r')
            until(b'app exited')
        finally:
            signal.alarm(0)
            vm.terminate()

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    app=Path(tmp)/'desk.bin'
    sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0','apps/workbench.vir','-o',app],check=True)
    sp.run(['python3','tools/install.py',disk,'0',app],check=True)
    boot(False)
    boot(True)
    print('foreground, UTF-8 editor, object enumeration, counter and reboot OK')
