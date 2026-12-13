"""Automated two-process encrypted UDP test for S12.6* Automatic Desync Self-Healing (Ev::Resync = 26).

Spawns two real fakepeer.exe processes on a free ephemeral UDP port (0) under 10% packet loss
with --scenario resync:
  - Host owns 2 shared S3.1 vehicles + EXTRASUNNY weather
  - Guest starts with mismatched weather AND intentionally drops 1 remote vehicle locally
  - SyncMonitor evaluates real 5 s SyncChecks -> 2 consecutive DESYNC checks (~10 s)
  - Guest automatically triggers Ev::Resync (26) Request -> Host resends Weather + missing Create + EntitySummary + Ack
  - Guest heals both world & entity census and returns to SyncLevel::Ok without disconnecting!
"""

import os
import re
import socket
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor


def free_udp_port() -> int:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def parse_last(out: str, pat: str):
    hits = re.findall(pat, out)
    return hits[-1] if hits else None


def main() -> int:
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build/s124"
    exe = os.path.join(build_dir, "Release", "fakepeer.exe")
    if not os.path.isfile(exe):
        print(f"ERROR: {exe} not found", file=sys.stderr)
        return 2

    port = free_udp_port()
    host = subprocess.Popen(
        [exe, "--listen", "--port", str(port), "--scenario", "resync",
         "--loss", "10", "--lag", "20", "--seconds", "26", "--verbose"],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace",
    )
    guest = subprocess.Popen(
        [exe, "--host", "127.0.0.1", "--port", str(port), "--scenario", "resync",
         "--loss", "10", "--lag", "20", "--seconds", "26", "--verbose"],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace",
    )
    with ThreadPoolExecutor(max_workers=2) as pool:
        f_h = pool.submit(host.communicate, 60)
        f_g = pool.submit(guest.communicate, 60)
        h_out, _ = f_h.result()
        g_out, _ = f_g.result()

    if host.returncode != 0 or guest.returncode != 0:
        print("HOST:\n", h_out)
        print("GUEST:\n", g_out)
        raise AssertionError(f"fakepeer exit host={host.returncode} guest={guest.returncode}")

    pat = r"resync auto=(\d+) tx=(\d+) rx=(\d+) sum=(\d+) ack=(\d+) resent=(\d+) pruned=(\d+) sync=(\S+(?: \S+)?) rem=(\d+) healed=(\d+)"
    hs = parse_last(h_out, pat)
    gs = parse_last(g_out, pat)
    if not hs or not gs:
        print("HOST:\n", h_out)
        print("GUEST:\n", g_out)
        raise AssertionError("missing resync summary line")

    h_rx, h_resent = int(hs[2]), int(hs[5])
    g_auto, g_tx, g_sum, g_ack, g_rem, g_healed = (
        int(gs[0]), int(gs[1]), int(gs[3]), int(gs[4]), int(gs[8]), int(gs[9])
    )

    assert g_auto >= 1 and g_tx >= 1, f"S12.6 guest did not auto-trigger Ev::Resync after 2x DESYNC: G={gs}"
    assert h_rx >= 1 and h_resent >= 1, f"S12.6 host did not serve resync delta: H={hs}"
    assert g_sum >= 1 and g_ack >= 1, f"S12.6 guest did not receive EntitySummary+Ack: G={gs}"
    assert g_rem >= 2 and g_healed == 1, f"S12.6 guest did not recover to In sync with 2 entities: G={gs}"

    print(
        f"PASS resync_s126_udp  H(rx={h_rx},resent={h_resent}) "
        f"G(auto={g_auto},tx={g_tx},sum={g_sum},ack={g_ack},rem={g_rem},healed={g_healed})"
    )
    print("ALL S12.6 RESYNC UDP TESTS PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
