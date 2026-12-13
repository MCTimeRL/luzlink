"""S3.1 loopback tests using the two real encrypted UDP endpoints. No game required."""
import csv
from pathlib import Path
import re
import socket
import subprocess
import sys
import tempfile
import time


def run(build, scenario, count, takeover=False):
    exe = build / "Release" / "fakepeer.exe"
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        port = str(sock.getsockname()[1])
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        def peer(name, *args):
            cmd = [str(exe), "--port", port, "--verbose", "--netlog", name + ".csv", *args]
            return subprocess.Popen(cmd, cwd=tmp, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    creationflags=subprocess.CREATE_NO_WINDOW)

        outputs = []
        with peer("host", "--listen", "--stand", "5", "5", "5", "--scenario", scenario,
                  "--loss", "6", "--dup", "10", "--lag", "25", "--jitter", "15",
                  "--seed", "31", "--seconds", "7") as host:
            time.sleep(.25)
            mode = ["--scenario", "takeover"] if takeover else []
            with peer("guest", "--host", "127.0.0.1", "--stand", "8", "5", "5",
                      "--seconds", "6", *mode) as guest:
                for proc in (host, guest):
                    log = proc.communicate(timeout=14)[0].decode(errors="replace")
                    if proc.returncode or "connected with" not in log:
                        raise RuntimeError(log)
                    outputs.append(log)

        hashes = [re.findall(rf"entities {count} hash ([0-9A-F]{{16}})", log) for log in outputs]
        if any(len(h) < 3 for h in hashes) or hashes[0][-1] != hashes[1][-1] or int(hashes[0][-1], 16) == 0:
            raise RuntimeError(outputs)
        if takeover and ("entity event 5 id 1 epoch 2" not in outputs[1] or
                         "entity event 6 id 1 epoch 2" not in outputs[0] or len(set(hashes[0])) != 2):
            raise RuntimeError(outputs)
        with (Path(tmp) / "guest.csv").open(newline="") as stream:
            rows = list(csv.DictReader(stream))
        states = sum(int(r["entity_in"]) for r in rows)
        events = sum(int(r["ev_entity_in"]) for r in rows)
        if events != count + int(takeover) or states < count or any(None in r for r in rows):
            raise RuntimeError((scenario, states, events, outputs))
        print(f"PASS {scenario}  count={count}  hash={hashes[0][-1]}  states={states}  events={events}")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    build = root / (sys.argv[1] if len(sys.argv) > 1 else "build")
    run(build, "entity", 1, takeover=True)
    run(build, "entities", 4)
    run(build, "crowd", 50)
