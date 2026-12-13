"""S5.2-S5.4 loopback test: two real encrypted UDP fakepeer endpoints (ephemeral port 0). No game required."""
from pathlib import Path
import re
import socket
import subprocess
import sys
import tempfile
import time


def run_pair(build, host_args, guest_args, seconds):
    exe = build / "Release" / "fakepeer.exe"
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        port = str(sock.getsockname()[1])
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        # Logs go to files: a pipe that nobody drains would stall the second process after a few kilobytes.
        def spawn(role, extra, secs):
            cmd = [str(exe), "--port", port, "--verbose", "--seconds", str(secs), *extra]
            with open(Path(tmp) / (role + ".log"), "wb") as out:
                return subprocess.Popen(cmd, cwd=tmp, stdout=out, stderr=subprocess.STDOUT,
                                        creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))

        with spawn("host", ["--listen", *host_args], seconds + 1) as host:
            time.sleep(0.25)
            with spawn("guest", ["--host", "127.0.0.1", *guest_args], seconds) as guest:
                host.wait(timeout=seconds + 15)
                guest.wait(timeout=seconds + 15)
        h_log, g_log = ((Path(tmp) / f"{r}.log").read_text(errors="replace") for r in ("host", "guest"))
        if host.returncode or guest.returncode or "connected with" not in h_log or "connected with" not in g_log:
            raise RuntimeError(("connect failed", h_log, g_log))
        return h_log, g_log


def check_receiver(name, log):
    """LOG is the side that watches the other one's scripted 12 s cycle."""
    throws = re.findall(r"throw event sub=(\d) id=(\d+) state=(\d) est=(\d) weapon=0x([0-9A-F]{8}) ok=(\d)", log)
    starts = [t for t in throws if t[0] == "5"]
    if len(starts) != 3 or any(t[5] != "1" for t in starts):
        raise RuntimeError((name, "expected 3 accepted throw starts (grenade, rocket, unseen)", throws, log))
    if len({t[1] for t in starts}) != 3:
        raise RuntimeError((name, "throw ids must differ", starts))
    if [t[3] for t in starts] != ["0", "0", "1"]:
        raise RuntimeError((name, "only the unseen throw is estimated", starts))
    moving = [t for t in throws if t[0] == "6" and t[2] == "0"]
    ended = [t for t in throws if t[0] == "6" and t[2] == "2"]
    if len(moving) < 4:
        raise RuntimeError((name, "expected position corrections in flight", throws))
    if [t[1] for t in ended] != [starts[0][1], starts[1][1]]:
        raise RuntimeError((name, "grenade and rocket must end as exploded, once each", ended, log))
    blasts = re.findall(r"explosion event sub=1 id=\d+ ok=(\d)", log)
    if blasts != ["1", "1"]:
        raise RuntimeError((name, "each real throw explodes exactly once", blasts, log))
    if "throw remote active=1" not in log or log.rstrip().rfind("throw remote active=0") < 0:
        raise RuntimeError((name, "remote projectiles never appeared or never cleared", log))

    states = [(int(w, 16), int(f), int(s))
              for w, f, s in re.findall(r"combat weapon=0x([0-9A-F]{8}) flags=(\d+) shots=(\d+)", log)]
    if not states:
        raise RuntimeError((name, "no combat state", log))
    if not any(w == 0x73C0E6BD for w, _, _ in states):
        raise RuntimeError((name, "shotgun never seen", states))
    if not any(f & 8 for _, f, _ in states):
        raise RuntimeError((name, "silenced flag never seen", states))
    if max(s for _, _, s in states) < 8:
        raise RuntimeError((name, "shot counter too low", states))


def test_clean_line(build):
    h_log, g_log = run_pair(build, ["--stand", "0", "0", "10", "--scenario", "combat"],
                            ["--stand", "15", "0", "10", "--scenario", "combat"], seconds=13)
    check_receiver("guest (clean)", g_log)


def test_bad_line(build):
    """30% loss, 80 ms lag, jitter and duplicates on the sender: reliable events still arrive once and in order."""
    h_log, g_log = run_pair(
        build,
        ["--stand", "0", "0", "10", "--scenario", "combat", "--loss", "30", "--lag", "80", "--jitter", "40",
         "--dup", "10", "--seed", "53"],
        ["--stand", "15", "0", "10"],
        seconds=14,
    )
    # The guest only listens here: the host's cycle is what counts. Unreliable combat states may be missing.
    throws = re.findall(r"throw event sub=(\d) id=(\d+) state=(\d)", g_log)
    ids = [t[1] for t in throws if t[0] == "5"]
    ended = [t[1] for t in throws if t[0] == "6" and t[2] == "2"]
    if len(ids) < 3 or len(set(ids[:3])) != 3:
        raise RuntimeError(("bad line: throw starts missing or doubled", throws, g_log))
    if ended[:2] != ids[:2] or len(ended) != len(set(ended)):
        raise RuntimeError(("bad line: throw ends missing or doubled", throws, g_log))


def main():
    build = Path(sys.argv[1] if len(sys.argv) > 1 else "build/s5").resolve()
    for test in (test_clean_line, test_bad_line):
        test(build)
        print("ok", test.__name__)


if __name__ == "__main__":
    main()
