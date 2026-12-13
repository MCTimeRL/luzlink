"""S2.4 loopback smoke test. Run after building fakepeer. No game, no existing session."""
import csv
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time


def main():
    root = Path(__file__).resolve().parents[1]
    build = root / (sys.argv[1] if len(sys.argv) > 1 else "build")
    exe = build / "Release" / "fakepeer.exe"
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        port = str(sock.getsockname()[1])
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        def peer(name, *args):
            return subprocess.Popen([str(exe), "--port", port, "--netlog", name + ".csv", *args],
                                    cwd=tmp, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    creationflags=subprocess.CREATE_NO_WINDOW)

        with peer("sender", "--listen", "--stand", "5", "5", "5", "--scenario", "gesture",
                  "--seconds", "6") as sender:
            time.sleep(0.35)
            with peer("receiver", "--host", "127.0.0.1", "--stand", "8", "5", "5",
                      "--seconds", "7") as receiver:
                for proc in (receiver, sender):
                    output = proc.communicate(timeout=14)[0].decode(errors="replace")
                    if proc.returncode or "connected with" not in output:
                        raise RuntimeError(output)
        for name, direction in (("sender", "out"), ("receiver", "in")):
            with (Path(tmp) / (name + ".csv")).open(newline="") as stream:
                rows = list(csv.DictReader(stream))
            edges = sum(int(r["ev_anim_" + direction]) for r in rows)
            updates = sum(int(r["anim_" + direction]) for r in rows)
            print(f"{name}: {edges} reliable edges, {updates} refreshes")
            if edges != 2 or updates < 5:
                raise RuntimeError("Missing gesture start, end or refreshes")


if __name__ == "__main__":
    main()
