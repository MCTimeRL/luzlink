"""S2.6 loopback smoke test. Run after building fakepeer. No game, no existing session."""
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
            return subprocess.Popen(
                [str(exe), "--port", port, "--netlog", name + ".csv", *args],
                cwd=tmp,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                creationflags=subprocess.CREATE_NO_WINDOW,
            )

        with peer(
            "sender",
            "--listen",
            "--stand", "5", "5", "5",
            "--scenario", "appearance",
            "--outfit", "0x9D26590D",
            "--kit", "0x11111111:0x2",
            "--kit", "0x22222222",
            "--seconds", "6",
        ) as sender:
            time.sleep(0.35)
            with peer(
                "receiver",
                "--host", "127.0.0.1",
                "--stand", "8", "5", "5",
                "--verbose",
                "--seconds", "7",
            ) as receiver:
                out_r = receiver.communicate(timeout=16)[0].decode(errors="replace")
                out_s = sender.communicate(timeout=16)[0].decode(errors="replace")
                if receiver.returncode or "connected with" not in out_r:
                    raise RuntimeError("receiver failed:\n" + out_r)
                if sender.returncode or "connected with" not in out_s:
                    raise RuntimeError("sender failed:\n" + out_s)
                if "partner appearance #" not in out_r or "0x9D26590D" not in out_r or "2 kits" not in out_r:
                    raise RuntimeError("receiver missed appearance payload:\n" + out_r)

        for name, direction in (("sender", "out"), ("receiver", "in")):
            with (Path(tmp) / (name + ".csv")).open(newline="") as stream:
                rows = list(csv.DictReader(stream))
            ev_count = sum(int(r["ev_appear_" + direction]) for r in rows)
            print(f"{name}: {ev_count} reliable appearance events")
            if ev_count < 2:
                raise RuntimeError(f"{name}: expected >= 2 appearance events (initial + phase 1), got {ev_count}")


if __name__ == "__main__":
    main()
