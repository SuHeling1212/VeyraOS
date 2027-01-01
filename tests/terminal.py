"""Run after the foreground terminal build, with its matching VEYRA_DISK."""
import json, os, select, subprocess, time

events = []
start = time.monotonic()
prompt = b'> '


def response(expected):
    buf = b''
    deadline = time.monotonic() + 12
    while not buf.endswith(prompt):
        assert select.select([vm.stdout], [], [], max(0, deadline-time.monotonic()))[0], buf
        chunk = os.read(vm.stdout.fileno(), 4096)
        assert chunk, buf
        events.append([time.monotonic()-start, chunk.hex()])
        buf += chunk
    assert b'VEYRA' not in buf and b'Local objects' not in buf
    print(buf.decode(), flush=True)
    assert expected.encode() in buf, buf


def command(text, expected):
    time.sleep(.85)
    for c in text+'\r':
        vm.stdin.write(c.encode())
        vm.stdin.flush()
        time.sleep(.09)
    response(expected)


note = '你好，Veyra！'
for boot in range(2):
    events.append([time.monotonic()-start, ''])
    with subprocess.Popen(['./run.sh'], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as vm:
        try:
            response('init started')
            command('clear', '\x1b[0;97;40m\x1b[2J\x1b[1;1H> ')
            if not boot:
                command('help', 'List saved objects')
                command('write notes.first '+note, 'Saved')
            command('ls', 'notes.first')
            command('read notes.first', '  '+note)
            if boot:
                command('\x1b[A', '  '+note)
            time.sleep(1.6)
        finally:
            vm.terminate()
if os.getenv('TRACE'):
    with open(os.environ['TRACE'], 'w') as f:
        json.dump(events, f)
