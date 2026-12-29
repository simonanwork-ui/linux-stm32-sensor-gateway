import csv
import json
import os
from pathlib import Path
import pty
import signal
import socket
import subprocess as sp
import tempfile
import termios
import time

sample = Path('sample.v1').read_bytes().strip()
frame = sample + b'\r\n'


def port():
    with socket.socket() as sock:
        sock.bind(('127.0.0.1', 0))
        return str(sock.getsockname()[1])


def run(data, path, p, expected=0):
    result = sp.run(['./gateway', '-', path, p], input=data,
                    stderr=sp.PIPE, timeout=5)
    assert result.returncode == expected, result.stderr
    return result.stderr


def device(link):
    master, slave = pty.openpty()
    link.symlink_to(os.ttyname(slave))
    return master, slave


def ready(proc, token):
    import select
    deadline = time.monotonic() + 4
    while time.monotonic() < deadline:
        if select.select([proc.stderr], [], [], .2)[0]:
            msg = proc.stderr.readline()
            assert msg, proc.poll()
            if token in msg:
                return
    raise AssertionError(token)


def rows(path):
    with path.open() as f:
        return list(csv.DictReader(f))


with tempfile.TemporaryDirectory() as tmp:
    link = Path(tmp) / 'uart'
    path = Path(tmp) / 'log.csv'
    bad = [sample.replace(b'32.0', v) for v in
           (b'"1"', b'NaN', b'01', b'1.', b'1e999', b'null', b'true')]
    bad += [sample.replace(b'1000', v) for v in
            (b'-1', b'1.0', b'4294967296')]
    bad += [sample.replace(b'hum', b'temp'), sample+b'x',
            sample.replace(b'ok":1', b'ok":2'), b'DATA:{}', b'x'*600]
    log = run(b'\n'.join(bad)+b'\n'+frame+sample, path, port())
    assert b'malformed=15' in log and len(rows(path)) == 1, log
    run(frame, path, port())
    assert len(rows(path)) == 2
    run(frame, link, '65536', 2)
    link.write_text('temp,hum\n')
    run(frame, link, port(), 1)
    assert link.read_text() == 'temp,hum\n'
    link.unlink()
    master, slave = device(link)
    p = port()
    with sp.Popen(['./gateway', link, path, p], stderr=sp.PIPE, bufsize=0) as proc:
        try:
            ready(proc, b'connected')
            attrs = termios.tcgetattr(slave)
            assert attrs[4:6] == [termios.B115200]*2
            assert not attrs[3] & (termios.ICANON | termios.ECHO)
            run(frame, path, p, 1)
            addr = ('127.0.0.1', int(p))
            with socket.create_connection(addr, 3) as a, socket.create_connection(addr, 3) as b:
                stream = a.makefile('rb')
                os.write(master, b'boot\r\nWARNING\r\nERROR\nMonitor\n\nDATA:bad\n'+frame[:17])
                time.sleep(.05)
                os.write(master, frame[17:]+frame.replace(b'ok":1', b'ok":0')+frame[:25])
                first, second = stream.readline(), stream.readline()
                with b.makefile('rb') as other:
                    assert [first, second] == [other.readline(), other.readline()]
                b.close()
                assert json.loads(first)['temp'] == 32
                assert json.loads(second)['roll'] is None
                assert rows(path)[-1]['temp'] == rows(path)[-1]['pitch'] == ''
                link.unlink()
                os.close(master)
                os.close(slave)
                ready(proc, b'disconnected')
                master, slave = device(link)
                ready(proc, b'serial connected')
                os.write(master, frame[25:]+frame.replace(b'1000', b'4294967295'))
                assert json.loads(stream.readline())['tick'] == 4294967295
                stream.close()
            proc.terminate()
            assert proc.wait(3) == 0 and len(rows(path)) == 5
        finally:
            if proc.poll() is None:
                proc.kill()
            os.close(master)
            os.close(slave)
    link.unlink()
    with sp.Popen(['./gateway', link, path, port()], stderr=sp.PIPE, bufsize=0) as proc:
        try:
            ready(proc, b'retry')
            proc.send_signal(signal.SIGINT)
            assert proc.wait(3) == 0
        finally:
            if proc.poll() is None:
                proc.kill()
print('stdin, CSV, PTY, TCP, reconnect, signals OK')
