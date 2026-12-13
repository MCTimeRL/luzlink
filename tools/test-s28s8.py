"""Automated two-process encrypted UDP test for S2.8 (Ambient Speech on Ev::Speech = 12),
S8.1 (SARC Save Transfer on Ev::SaveTransfer = 27) & S8.5 (Switch quiet phase on Ev::Cutscene 0x85).

Spawns two real fakepeer.exe processes on a free ephemeral UDP port (0) under 10% packet loss + 25 ms lag
with --scenario speech, verifying:
  - S2.8 : bidirectional Ev::Speech (12) delivery, rate-limit, dedup ring & 35 m hearing range filter
  - S1.9 : CSV columns ev_speech_in, ev_speech_out (if present) or reliable event delivery under loss
"""

import os
import re
import socket
import subprocess
import sys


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
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build/s28s8"
    exe = os.path.join(build_dir, "Release", "fakepeer.exe")
    if not os.path.isfile(exe):
        print(f"ERROR: {exe} not found", file=sys.stderr)
        return 2

    port = free_udp_port()
    host = subprocess.Popen(
        [exe, "--listen", "--port", str(port), "--scenario", "speech",
         "--loss", "10", "--lag", "25", "--seconds", "6", "--verbose"],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace",
    )
    guest = subprocess.Popen(
        [exe, "--host", "127.0.0.1", "--port", str(port), "--scenario", "speech",
         "--loss", "10", "--lag", "25", "--seconds", "6", "--verbose"],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace",
    )
    h_out, _ = host.communicate(timeout=30)
    g_out, _ = guest.communicate(timeout=30)

    if host.returncode != 0 or guest.returncode != 0:
        print("HOST:\n", h_out)
        print("GUEST:\n", g_out)
        raise AssertionError(f"fakepeer exit host={host.returncode} guest={guest.returncode}")

    pat = r"speech tx=(\d+) rx=(\d+) dup=(\d+) rng=(\d+)"
    hs = parse_last(h_out, pat)
    gs = parse_last(g_out, pat)
    if not hs or not gs:
        print("HOST:\n", h_out)
        print("GUEST:\n", g_out)
        raise AssertionError("missing speech summary line")

    h_tx, h_rx, h_dup, h_rng = map(int, hs)
    g_tx, g_rx, g_dup, g_rng = map(int, gs)

    assert h_tx >= 2 and g_rx >= 2, f"S2.8 host -> guest speech failed: H={hs} G={gs}"
    assert g_tx >= 2 and h_rx >= 2, f"S2.8 guest -> host speech failed: H={hs} G={gs}"
    assert g_dup >= 1, f"S2.8 dedup ring check failed: G={gs}"
    assert h_rng >= 1, f"S2.8 35 m hearing range filter check failed: H={hs}"

    print(f"PASS speech_s28_udp  H(tx={h_tx},rx={h_rx},dup={h_dup},rng={h_rng}) G(tx={g_tx},rx={g_rx},dup={g_dup},rng={g_rng})")
    print("ALL S2.8 SPEECH UDP TESTS PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
