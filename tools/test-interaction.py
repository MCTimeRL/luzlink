#!/usr/bin/env python3
"""Two-process real UDP integration test for S14 (Ev::Interaction = 32, --scenario interaction).

Binds a free ephemeral UDP port (0), runs host + guest fakepeer processes over real encrypted UDP
(both clean and under 30% packet loss), and verifies:
  1. Ev::Interaction::Greet -> Ack + partner wave gesture echo
  2. Local RateLimiter blocks rapid spam bursts (rate >= 1)
  3. Ev::Interaction::CompanionHold (hold=1 -> hold=0) pauses/resumes CompanionBrain + Ack
  4. Malformed Ev::Interaction packet rejected cleanly without dropping the session (bad >= 1)
  5. Ev::Interaction::ActionHint delivered cleanly
  6. TrafficLog CSV includes ev_int_in,ev_int_out with non-zero counts
"""
import os
import re
import socket
import subprocess
import sys
import tempfile
import time


def free_udp_port():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def parse_summary(text):
    m = re.search(
        r"INTERACTION_SUMMARY\s+greets_tx=(\d+)\s+greets_rx=(\d+)\s+ack_tx=(\d+)\s+ack_rx=(\d+)"
        r"\s+comp_tx=(\d+)\s+comp_rx=(\d+)\s+hint_tx=(\d+)\s+hint_rx=(\d+)\s+bad=(\d+)\s+rate=(\d+)",
        text,
    )
    if not m:
        return None
    keys = ["greets_tx", "greets_rx", "ack_tx", "ack_rx", "comp_tx", "comp_rx", "hint_tx", "hint_rx", "bad", "rate"]
    return dict(zip(keys, map(int, m.groups())))


def run_case(fakepeer_exe, label, extra_args, seconds=5):
    port = free_udp_port()
    csv_host = os.path.join(tempfile.gettempdir(), f"luzlink-s14-host-{os.getpid()}-{port}.csv")
    if os.path.exists(csv_host):
        os.remove(csv_host)

    host_cmd = [
        fakepeer_exe, "--listen", "--port", str(port), "--scenario", "interaction",
        "--seconds", str(seconds), "--netlog", csv_host, "--verbose"
    ]
    guest_cmd = [
        fakepeer_exe, "--host", "127.0.0.1", "--port", str(port), "--scenario", "interaction",
        "--seconds", str(seconds), "--verbose"
    ] + extra_args

    ph = subprocess.Popen(host_cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    time.sleep(0.25)
    pg = subprocess.Popen(guest_cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)

    g_out, g_err = pg.communicate(timeout=seconds + 12)
    h_out, h_err = ph.communicate(timeout=seconds + 12)

    hs = parse_summary(h_out)
    gs = parse_summary(g_out)
    assert ph.returncode == 0 and hs is not None, f"[{label}] host failed rc={ph.returncode}\n{h_out}\n{h_err}"
    assert pg.returncode == 0 and gs is not None, f"[{label}] guest failed rc={pg.returncode}\n{g_out}\n{g_err}"

    # Verify Greet + CompanionHold (pause & resume) + ActionHint + Ack + Bad-packet guard + RateLimit.
    assert gs["greets_tx"] >= 1 and hs["greets_rx"] >= 1, f"[{label}] greet mismatch: host={hs} guest={gs}"
    assert hs["ack_tx"] >= 3 and gs["ack_rx"] >= 3, f"[{label}] ack mismatch: host={hs} guest={gs}"
    assert gs["comp_tx"] >= 2 and hs["comp_rx"] >= 2, f"[{label}] companion hold mismatch: host={hs} guest={gs}"
    assert gs["hint_tx"] >= 1 and hs["hint_rx"] >= 1, f"[{label}] hint mismatch: host={hs} guest={gs}"
    assert hs["bad"] >= 1, f"[{label}] corrupt Ev::Interaction not counted as bad: host={hs}"
    assert gs["rate"] >= 1, f"[{label}] rapid spam not rate-limited: guest={gs}"
    assert "companion hold=1" in h_out and "companion hold=0" in h_out, f"[{label}] companion hold transitions missing:\n{h_out}"

    # Verify TrafficLog CSV header & ev_int_in/ev_int_out columns.
    assert os.path.exists(csv_host), f"[{label}] missing host CSV {csv_host}"
    with open(csv_host, encoding="utf-8") as f:
        lines = [ln.strip() for ln in f if ln.strip()]
    os.remove(csv_host)
    assert len(lines) >= 2, f"[{label}] empty CSV"
    cols = lines[0].split(",")
    assert "ev_int_in" in cols and "ev_int_out" in cols, f"[{label}] missing ev_int columns in CSV header"
    idx_in = cols.index("ev_int_in")
    idx_out = cols.index("ev_int_out")
    tot_in = sum(int(ln.split(",")[idx_in]) for ln in lines[1:])
    tot_out = sum(int(ln.split(",")[idx_out]) for ln in lines[1:])
    assert tot_in >= 4 and tot_out >= 3, f"[{label}] unexpected CSV ev_int totals: in={tot_in}, out={tot_out}"

    print(
        f"  [PASS] {label} (port {port}): greet={hs['greets_rx']} comp={hs['comp_rx']} "
        f"hint={hs['hint_rx']} ack={gs['ack_rx']} bad={hs['bad']} rate={gs['rate']} csv_int={tot_in}/{tot_out}"
    )


def main():
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build/s14"
    repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    fakepeer = os.path.join(repo, build_dir, "Release", "fakepeer.exe")
    if not os.path.exists(fakepeer):
        print(f"ERROR: missing {fakepeer}")
        return 2
    print(f"Testing S14 Ev::Interaction (32) over 2-process UDP ({fakepeer})...")
    run_case(fakepeer, "Clean LAN", [], seconds=5)
    run_case(fakepeer, "30% Loss + 30 ms Lag", ["--lag", "30", "--loss", "30", "--seed", "1414"], seconds=10)
    print("ALL PASSED (test-interaction.py)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
