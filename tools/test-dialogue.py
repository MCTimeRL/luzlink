#!/usr/bin/env python3
"""Automated 2-process UDP integration test for S8.6 (Ev::Dialogue = 29) & S8.10 (SaveCheckpoint/SaveAck).

Runs two real fakepeer processes over loopback UDP on an ephemeral free port (0) under both LAN and 15% DSL loss,
verifying:
  1. --scenario dialogue: phone call start/end, conversation start/end, 2 host lines + duplicate probe blocked,
     speech replay queued on guest, bidirectional guest reply line, and CSV ev_dlg_in,ev_dlg_out alignment.
  2. --scenario story_save: host mission start + pass (auto SaveCheckpoint) + manual SaveCheckpoint,
     guest atomic CoopProfile SaveAck replies, far mission entity counter, and CSV ev_mission_in,ev_mission_out.
"""
import csv
import os
import re
import socket
import subprocess
import sys
import tempfile
import time


def pick_free_udp_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def find_fakepeer(build_dir: str) -> str:
    candidates = [
        os.path.join(build_dir, "Release", "fakepeer.exe"),
        os.path.join(build_dir, "Debug", "fakepeer.exe"),
        os.path.join(build_dir, "fakepeer.exe"),
    ]
    for p in candidates:
        if os.path.exists(p):
            return p
    raise FileNotFoundError(f"fakepeer.exe not found under {build_dir}")


def run_pair(exe: str, scenario: str, net_args: list[str], seconds: int = 5):
    port = pick_free_udp_port()
    with tempfile.TemporaryDirectory(prefix=f"lz-{scenario}-") as tmp:
        h_csv = os.path.join(tmp, "host.csv")
        g_csv = os.path.join(tmp, "guest.csv")
        host_cmd = [
            exe, "--listen", "--port", str(port), "--scenario", scenario,
            "--seconds", str(seconds), "--netlog", h_csv, "--verbose",
        ] + net_args
        guest_cmd = [
            exe, "--host", "127.0.0.1", "--port", str(port), "--scenario", scenario,
            "--seconds", str(seconds), "--netlog", g_csv, "--verbose",
        ] + net_args

        hp = subprocess.Popen(host_cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        time.sleep(0.25)
        gp = subprocess.Popen(guest_cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        h_out, _ = hp.communicate(timeout=seconds + 20)
        g_out, _ = gp.communicate(timeout=seconds + 20)
        if hp.returncode != 0 or gp.returncode != 0:
            raise AssertionError(
                f"{scenario} exited non-zero: host={hp.returncode} guest={gp.returncode}\n"
                f"HOST:\n{h_out}\nGUEST:\n{g_out}"
            )
        h_rows, g_rows = [], []
        for path, dest in ((h_csv, h_rows), (g_csv, g_rows)):
            with open(path, newline="", encoding="utf-8") as f:
                rdr = list(csv.DictReader(f))
                assert len(rdr) >= 2, f"CSV too short: {path}"
                dest.extend(rdr)
        return h_out, g_out, h_rows, g_rows


def check_dialogue(exe: str, label: str, net_args: list[str]):
    h_out, g_out, h_rows, g_rows = run_pair(exe, "dialogue", net_args, seconds=5)
    m_h = re.findall(r"dialogue lines=(\d+)/(\d+) calls=(\d+)/(\d+) sub=(\d+) phone=(\d+)/(\d+) replay=(\d+) dup=(\d+)", h_out)
    m_g = re.findall(r"dialogue lines=(\d+)/(\d+) calls=(\d+)/(\d+) sub=(\d+) phone=(\d+)/(\d+) replay=(\d+) dup=(\d+)", g_out)
    assert m_h and m_g, f"[{label}] missing dialogue summary\nHOST:\n{h_out}\nGUEST:\n{g_out}"
    hs_tx, hs_rx, hc_tx, hc_rx, _, _, _, h_rep, h_dup = map(int, m_h[-1])
    gs_tx, gs_rx, gc_tx, gc_rx, _, _, _, g_rep, g_dup = map(int, m_g[-1])
    assert hs_tx >= 2 and hs_rx >= 1, f"[{label}] host lines tx/rx={hs_tx}/{hs_rx}"
    assert gs_rx >= 2 and gs_tx >= 1, f"[{label}] guest lines tx/rx={gs_tx}/{gs_rx}"
    assert hc_tx >= 1 and gc_rx >= 1, f"[{label}] phone calls host_tx={hc_tx} guest_rx={gc_rx}"
    assert g_rep >= 2 and h_rep >= 1, f"[{label}] speech replays host={h_rep} guest={g_rep}"
    assert g_dup >= 1, f"[{label}] guest duplicate probe not blocked (dup={g_dup})"

    for name, rows in (("host", h_rows), ("guest", g_rows)):
        assert "ev_dlg_in" in rows[0] and "ev_dlg_out" in rows[0], f"[{label}] {name} CSV missing ev_dlg columns"
        assert None not in rows[0], f"[{label}] {name} CSV column mismatch"
    h_dlg_out = sum(int(r["ev_dlg_out"]) for r in h_rows)
    g_dlg_in = sum(int(r["ev_dlg_in"]) for r in g_rows)
    assert h_dlg_out >= 4 and g_dlg_in >= 4, f"[{label}] CSV ev_dlg host_out={h_dlg_out} guest_in={g_dlg_in}"
    print(f"  PASS dialogue ({label}): host tx/rx={hs_tx}/{hs_rx} guest tx/rx={gs_tx}/{gs_rx} dup={g_dup} csv={h_dlg_out}/{g_dlg_in}")


def check_story_save(exe: str, label: str, net_args: list[str]):
    secs = 7 if "--loss" in net_args else 5
    h_out, g_out, h_rows, g_rows = run_pair(exe, "story_save", net_args, seconds=secs)
    pat = r"mission phase=\d+ id=\d+ start=(\d+) end=(\d+) inv=\d+/\d+/\d+ conf=\d+ dup=\d+ obj=\d+ saves=(\d+)/(\d+) ack=(\d+)/(\d+) far=(\d+)"
    m_h = re.findall(pat, h_out)
    m_g = re.findall(pat, g_out)
    assert m_h and m_g, f"[{label}] missing story_save summary\nHOST:\n{h_out}\nGUEST:\n{g_out}"
    h_st, h_end, h_sv_s, h_sv_r, h_ak_s, h_ak_r, h_far = map(int, m_h[-1])
    g_st, g_end, g_sv_s, g_sv_r, g_ak_s, g_ak_r, _ = map(int, m_g[-1])
    assert h_st >= 1 and h_end >= 1 and g_st >= 1 and g_end >= 1, f"[{label}] mission lifecycle mismatch"
    assert h_sv_s >= 2 and g_sv_r >= 2, f"[{label}] SaveCheckpoints host_sent={h_sv_s} guest_recv={g_sv_r}"
    assert g_ak_s >= 2 and h_ak_r >= 2, f"[{label}] SaveAcks guest_sent={g_ak_s} host_recv={h_ak_r}"
    assert h_far == 5, f"[{label}] far mission counter mismatch ({h_far})"

    for name, rows in (("host", h_rows), ("guest", g_rows)):
        assert "ev_mission_in" in rows[0] and "ev_mission_out" in rows[0]
        assert None not in rows[0], f"[{label}] {name} CSV column mismatch"
    h_m_out = sum(int(r["ev_mission_out"]) for r in h_rows)
    h_m_in = sum(int(r["ev_mission_in"]) for r in h_rows)
    assert h_m_out >= 4 and h_m_in >= 2, f"[{label}] CSV ev_mission host out/in={h_m_out}/{h_m_in}"
    print(f"  PASS story_save ({label}): saves={h_sv_s}/{g_sv_r} acks={g_ak_s}/{h_ak_r} far={h_far} csv={h_m_out}/{h_m_in}")


def main():
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build/s83610"
    exe = find_fakepeer(build_dir)
    print(f"Testing S8.6 dialogue & S8.10 story_save against {exe}")
    check_dialogue(exe, "LAN", ["--net", "lan"])
    check_dialogue(exe, "DSL+15% loss", ["--net", "dsl", "--loss", "15"])
    check_story_save(exe, "LAN", ["--net", "lan"])
    check_story_save(exe, "DSL+15% loss", ["--net", "dsl", "--loss", "15"])
    print("ALL PASSED (test-dialogue.py)")


if __name__ == "__main__":
    main()
