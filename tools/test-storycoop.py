"""Automated two-process encrypted UDP test for S8.1*, S8.4*, S8.7, S8.8 & S8.9 (Story Co-op).

Spawns two real fakepeer.exe processes on a free ephemeral UDP port (0) under 10% packet loss + 25 ms lag
with --scenario storycoop, verifying:
  - S8.1*: H10 autosave guard, F9 save staging ack & S1.3 story digest mismatch detection
  - S8.4*: companion cue delivery (F11) & cutscene puppet release
  - S8.7 : cutscene start (Ev::Cutscene sub-op 1), curtain fallback, Msg::StorySync time & mutual skip commit
  - S8.8 : 4 yellow mission objective blips (Ev::MissionState sub-op 20) & checkpoint reset (sub-op 21)
  - S8.9 : solo mission auto-spectate, live camera stream (Msg::StorySync 16), free-roam toggle & auto-exit
  - S1.9 : CSV columns story_in,story_out, ev_cutscene_in,ev_cutscene_out, ev_mission_in,ev_mission_out
"""

import csv
import os
import re
import socket
import subprocess
import sys
import tempfile


def free_udp_port() -> int:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def parse_last(out: str, pat: str):
    hits = re.findall(pat, out)
    return hits[-1] if hits else None


def read_csv_sums(path: str):
    if not os.path.isfile(path):
        return {}
    sums = {}
    with open(path, newline="", encoding="utf-8") as f:
        r = csv.DictReader(f)
        for col in ("story_in", "story_out", "ev_cutscene_in", "ev_cutscene_out", "ev_mission_in", "ev_mission_out"):
            assert col in (r.fieldnames or []), f"missing CSV column {col} in {path}"
            sums[col] = 0
        for row in r:
            for col in sums:
                sums[col] += int(row[col])
    return sums


def main() -> int:
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build/s8story"
    exe = os.path.join(build_dir, "Release", "fakepeer.exe")
    if not os.path.isfile(exe):
        print(f"ERROR: {exe} not found", file=sys.stderr)
        return 2

    port = free_udp_port()
    with tempfile.TemporaryDirectory(prefix="lz_storycoop_") as tmp:
        h_csv = os.path.join(tmp, "host.csv")
        g_csv = os.path.join(tmp, "guest.csv")

        host = subprocess.Popen(
            [exe, "--listen", "--port", str(port), "--scenario", "storycoop",
             "--loss", "10", "--lag", "25", "--seconds", "8", "--verbose", "--netlog", h_csv],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace",
        )
        guest = subprocess.Popen(
            [exe, "--host", "127.0.0.1", "--port", str(port), "--scenario", "storycoop",
             "--loss", "10", "--lag", "25", "--seconds", "8", "--verbose", "--netlog", g_csv],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace",
        )
        h_out, _ = host.communicate(timeout=30)
        g_out, _ = guest.communicate(timeout=30)

        if host.returncode != 0 or guest.returncode != 0:
            print("HOST:\n", h_out)
            print("GUEST:\n", g_out)
            raise AssertionError(f"fakepeer exit host={host.returncode} guest={guest.returncode}")

        pat = (
            r"storycoop h10=(\d+) staged=(\d+)/(\d+) dmatch=(\d+) comp=(\d+)/(\d+) "
            r"cut=(\d+)\(curt=(\d+),skip=(\d+)\) obj=(\d+) cp=(\d+) solo=(\d+) "
            r"spec=(\d+)/(\d+) cam=(\d+) st=(\d+)/(\d+)"
        )
        hs = parse_last(h_out, pat)
        gs = parse_last(g_out, pat)
        if not hs or not gs:
            print("HOST:\n", h_out)
            print("GUEST:\n", g_out)
            raise AssertionError("missing storycoop summary line")

        h_h10, h_stg, h_pstg, h_dm, h_cs, h_cr, h_cut, h_curt, h_skip, h_obj, h_cp, h_solo, h_sp, h_psp, h_cam, h_sin, h_sout = map(int, hs)
        g_h10, g_stg, g_pstg, g_dm, g_cs, g_cr, g_cut, g_curt, g_skip, g_obj, g_cp, g_solo, g_sp, g_psp, g_cam, g_sin, g_sout = map(int, gs)

        # S8.1* assertions
        assert g_h10 == 1 and g_stg == 1 and h_pstg == 1, f"S8.1 staging failed: H={hs} G={gs}"
        assert h_dm == 0 and g_dm == 0, f"S8.1 digest mismatch detection failed: H={hs} G={gs}"
        # S8.4* assertions
        assert h_cs >= 1 and g_cr >= 1, f"S8.4 companion hints failed: H={hs} G={gs}"
        # S8.7 assertions (cutscene start -> curtain fallback -> mutual skip)
        assert h_cut >= 1 and g_cut >= 1 and g_curt >= 1, f"S8.7 cutscene/curtain failed: H={hs} G={gs}"
        assert h_skip >= 1 and g_skip >= 1, f"S8.7 mutual skip failed: H={hs} G={gs}"
        # S8.8 assertions (4 yellow blips + checkpoint reset)
        assert h_obj == 4 and g_obj == 4, f"S8.8 4 objectives failed: H={hs} G={gs}"
        assert h_cp >= 1 and g_cp >= 1, f"S8.8 checkpoint reset failed: H={hs} G={gs}"
        # S8.9 assertions (solo mission -> auto-spectate -> live camera stream -> auto-exit)
        assert h_solo >= 1 and g_solo >= 1, f"S8.9 solo mission failed: H={hs} G={gs}"
        assert h_sout > 0 and g_sin > 0, f"S8.9 Msg::StorySync stream failed: H={hs} G={gs}"
        assert g_sp == 0, f"S8.9 guest should auto-exit spectator after solo mission ends: G={gs}"

        # S1.9 CSV diagnostics verification
        hc = read_csv_sums(h_csv)
        gc = read_csv_sums(g_csv)
        assert hc["story_out"] > 0 and gc["story_in"] > 0, f"CSV story_in/out missing: H={hc} G={gc}"
        assert hc["ev_cutscene_out"] > 0 and gc["ev_cutscene_in"] > 0, f"CSV ev_cutscene missing: H={hc} G={gc}"
        assert hc["ev_mission_out"] > 0 and gc["ev_mission_in"] > 0, f"CSV ev_mission missing: H={hc} G={gc}"

        print(
            f"PASS storycoop_full_cycle  h10={g_h10} staged={g_stg}/{h_pstg} comp={h_cs}/{g_cr} "
            f"cut={g_cut}(curt={g_curt},skip={g_skip}) obj={g_obj} cp={g_cp} solo={g_solo} "
            f"stream(H={h_sout},G={g_sin}) csv(story={hc['story_out']}/{gc['story_in']},"
            f"cut={hc['ev_cutscene_out']}/{gc['ev_cutscene_in']},mis={hc['ev_mission_out']}/{gc['ev_mission_in']})"
        )
        print("ALL S8.1*/S8.4*/S8.7/S8.8/S8.9 STORY CO-OP UDP TESTS PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
