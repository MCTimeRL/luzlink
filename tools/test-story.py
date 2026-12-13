"""Two encrypted peers, synthetic SARC only. No game files or installed plugin required."""
import csv
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time


def main():
    root = Path(__file__).resolve().parents[1]
    build = root / (sys.argv[1] if len(sys.argv) > 1 else "build/s81")
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        port = str(sock.getsockname()[1])
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        def peer(name, *args):
            return subprocess.Popen([str(build / "Release/fakepeer.exe"), "--port", port, "--scenario", "story",
                                     "--loss", "10", "--seed", "72", "--netlog", name + ".csv", "--stand", "5", "5", "5", *args],
                                    cwd=tmp, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    creationflags=subprocess.CREATE_NO_WINDOW)

        with peer("host", "--listen", "--seconds", "17") as host:
            time.sleep(.35)
            with peer("guest", "--host", "127.0.0.1", "--seconds", "16") as guest:
                for p in (guest, host):
                    log = p.communicate(timeout=24)[0].decode(errors="replace")
                    if p.returncode or "encrypted" not in log or log.count("story verified 320370 bytes") != 1:
                        raise RuntimeError(f"{p.returncode} {log}")
                    if p is guest and not 0 <= log.find("story switch begin") < log.find("story switch end"):
                        raise RuntimeError(log)
        for name, direction in (("host", "out"), ("guest", "in")):
            with (Path(tmp) / (name + ".csv")).open(newline="") as stream:
                rows = list(csv.DictReader(stream))
            counts = [sum(int(r["ev_" + kind + "_" + direction]) for r in rows) for kind in ("save", "cutscene")]
            print(name, "save events / switch events", counts)
            if counts != [41, 3]:
                raise RuntimeError("Expected offer, 40 chunks and switch start, heartbeat, end")


if __name__ == "__main__":
    main()
