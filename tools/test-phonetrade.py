#!/usr/bin/env python3
"""Two-process live UDP verification for S15 (In-Game Smartphone, BuckMe Co-op, Pocket Cash,
Cross-Save Weapon+Attachments & Ammo Escrow, Decline Rollback, $0 Bank Fallback, Anti-Dupe,
Corrupt Packet Rejection & S1.9 CSV telemetry) over Ev::PhoneTrade (34).
Always binds a free ephemeral UDP port (0) per docs/richtlinien.md §2.5.

Usage:
    python -I tools/test-phonetrade.py [build-dir]
"""
import os
import re
import socket
import subprocess
import sys
import tempfile
import time


def free_udp_port() -> int:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def parse_summary(text: str) -> dict:
    m = re.search(r"PHONETRADE_SUMMARY\s+([^\r\n]+)", text)
    if not m:
        return {}
    out = {}
    for tok in m.group(1).split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            out[k] = int(v)
    return out


def run_case(exe: str, label: str, extra_guest_args: list[str], seconds: int) -> None:
    port = free_udp_port()
    with tempfile.TemporaryDirectory() as tmp:
        host_csv = os.path.join(tmp, "host.csv")
        guest_csv = os.path.join(tmp, "guest.csv")

        host_cmd = [
            exe, "--listen", "--port", str(port), "--scenario", "phonetrade",
            "--seconds", str(seconds), "--netlog", host_csv, "--verbose",
        ]
        guest_cmd = [
            exe, "--host", "127.0.0.1", "--port", str(port), "--scenario", "phonetrade",
            "--seconds", str(seconds), "--netlog", guest_csv, "--verbose",
        ] + extra_guest_args

        host = subprocess.Popen(host_cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        time.sleep(0.25)
        guest = subprocess.Popen(guest_cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        h_out, _ = host.communicate(timeout=seconds + 25)
        g_out, _ = guest.communicate(timeout=seconds + 25)

        if host.returncode != 0 or guest.returncode != 0:
            raise AssertionError(
                f"[{label}] nonzero exit host={host.returncode} guest={guest.returncode}\n"
                f"--- HOST ---\n{h_out}\n--- GUEST ---\n{g_out}"
            )

        hs = parse_summary(h_out)
        gs = parse_summary(g_out)
        if not hs or not gs:
            raise AssertionError(f"[{label}] missing PHONETRADE_SUMMARY\nHOST:\n{h_out}\nGUEST:\n{g_out}")

        checks = [
            ("host off_tx >= 5", hs.get("off_tx", 0) >= 5),
            ("host com_tx >= 4 (BuckMe + Pocket + Weapon + Ammo)", hs.get("com_tx", 0) >= 4),
            ("host dec_rx >= 1 (Weapon2 declined)", hs.get("dec_rx", 0) >= 1),
            ("host rb >= 1 (Weapon2 rolled back)", hs.get("rb", 0) >= 1),
            ("host fb >= 1 ($0 bank pocket fallback acked)", hs.get("fb", 0) >= 1),
            ("host bad >= 1 (corrupt Ev::PhoneTrade rejected)", hs.get("bad", 0) >= 1),
            ("guest off_rx >= 5", gs.get("off_rx", 0) >= 5),
            ("guest com_rx >= 4", gs.get("com_rx", 0) >= 4),
            ("guest dec_tx >= 1", gs.get("dec_tx", 0) >= 1),
            ("guest fb >= 1 ($0 bank pocket fallback applied)", gs.get("fb", 0) >= 1),
            ("guest dup >= 1 (duplicate offer blocked)", gs.get("dup", 0) >= 1),
        ]
        failed = [name for name, ok in checks if not ok]
        if failed:
            raise AssertionError(
                f"[{label}] failed checks: {failed}\nhost={hs}\nguest={gs}\n"
                f"--- HOST ---\n{h_out}\n--- GUEST ---\n{g_out}"
            )

        # Verify S1.9 CSV netlog contains ev_phonetrade_in,ev_phonetrade_out header and nonzero counters.
        with open(host_csv, "r", encoding="utf-8") as fh:
            lines = [ln.strip() for ln in fh if ln.strip()]
        assert lines and "ev_phonetrade_in,ev_phonetrade_out" in lines[0], (
            f"[{label}] missing ev_phonetrade CSV columns: {lines[:2]}"
        )
        cols = lines[0].split(",")
        i_in = cols.index("ev_phonetrade_in")
        i_out = cols.index("ev_phonetrade_out")
        total_in = sum(int(ln.split(",")[i_in]) for ln in lines[1:])
        total_out = sum(int(ln.split(",")[i_out]) for ln in lines[1:])
        assert total_in >= 5 and total_out >= 5, (
            f"[{label}] expected nonzero ev_phonetrade CSV counts, got in={total_in} out={total_out}"
        )

        print(f"[PASS] {label}: host={hs} guest={gs} csv_phonetrade=({total_in} in, {total_out} out)")


def main() -> int:
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build/s15"
    exe = os.path.join(build_dir, "Release", "fakepeer.exe")
    if not os.path.isfile(exe):
        print(f"ERROR: fakepeer.exe not found at {exe}", file=sys.stderr)
        return 2

    run_case(exe, "S15 Clean LAN (BuckMe + $0 Fallback + Pocket + Weapon Accept/Decline + Anti-Dupe + Corrupt)",
             [], seconds=6)
    run_case(exe, "S15 30% Packet Loss + 30 ms Lag (Reliable Ev::PhoneTrade Escrow Delivery)",
             ["--loss", "30", "--lag", "30", "--seed", "0x5150FACE"], seconds=10)
    print("ALL PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
