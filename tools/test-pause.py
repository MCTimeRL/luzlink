"""S1.7: verify real pause/resume events and movement silence with two fakepeers, no game."""
import csv
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time


def main():
    root = Path(__file__).resolve().parents[1]
    build = root / (sys.argv[1] if len(sys.argv) > 1 else 'build')
    exe = build / 'Release' / 'fakepeer.exe'
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(('127.0.0.1', 0))
        port = str(sock.getsockname()[1])
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        def peer(*args):
            return subprocess.Popen([str(exe), '--port', port, *args], cwd=tmp,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    creationflags=subprocess.CREATE_NO_WINDOW)

        with peer('--listen', '--seconds', '18', '--scenario', 'circle', '--stand', '5', '5', '5',
                  '--pause-every', '5') as sender:
            time.sleep(.35)
            with peer('--host', '127.0.0.1', '--stand', '8', '5', '5', '--seconds', '17',
                      '--netlog', 'receive.csv') as receiver:
                for p in (receiver, sender):
                    log = p.communicate(timeout=23)[0].decode(errors='replace')
                    if p.returncode or sum(line.startswith('connected with ') for line in log.splitlines()) != 1:
                        raise RuntimeError(f"fakepeer exited {p.returncode}: {log}")
                    if p is receiver and not (0 <= log.find('the other paused') < log.find('the other plays on')):
                        raise RuntimeError(log)
        with (Path(tmp) / 'receive.csv').open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        switches = [i for i, row in enumerate(rows) if int(row['ev_pause_in'])]
        counts = [int(row['ped_in']) for row in rows]
        print('pause/resume buckets:', switches, 'ped packets:', counts)
        if len(switches) != 2 or not 9 <= switches[1] - switches[0] <= 11:
            raise RuntimeError('Expected one ten-second pause')
        start, end = switches
        if not any(counts[:start]) or any(counts[start + 1:end]) or not any(counts[end:]):
            raise RuntimeError('Movement did not stop and resume correctly')


if __name__ == '__main__':
    main()
