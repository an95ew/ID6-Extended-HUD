"""Host checks for build/hud-worker: the dump stream and the car modes without a DSI library."""
import json
import os
import socket
import struct
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
WORKER = os.path.join(HERE, "..", "build", "hud-worker")


def run(*args, env=None):
    e = dict(os.environ)
    e.pop("ID6_FAKE_MOST", None)
    if env:
        e.update(env)
    return subprocess.run([WORKER, *args], capture_output=True, text=True, timeout=60, env=e)


def frames(*args):
    r = run("--dump", *args)
    assert r.returncode == 0, r.stderr
    lines = [json.loads(x) for x in r.stdout.splitlines()]
    return lines[0], lines[1:], r.stderr


def check_gear_blink():
    # Owner 2026-11-18: past the Shift point (default 6400) only the gear blinks, one flip per frame; under it, it stays.
    _, fs, err = frames("--seconds", "6", "--rtt", "260", "--in-flight", "16", "--layout", "split", "--canvas", "120x72", "--handles", "31,32",
                        "--palette", "3,4,3,4,3,4,4", "--backs", "fill", "--flash-ms", "0", "--shift-colour", "4")
    assert "0 timeouts" in err
    over = [f for f in fs if f["rpm"] >= 6400]
    under = [f for f in fs if 1500 < f["rpm"] < 6300]
    assert len(over) >= 4 and under
    assert all(f["gear"] for f in under), [f["gear"] for f in under]
    shown = [bool(f["gear"]) for f in over]
    assert True in shown and False in shown, shown
    runs = [f for f in fs]
    for a, b in zip(runs, runs[1:]):              # two frames in a row past the point never show the same phase
        if a["rpm"] >= 6400 and b["rpm"] >= 6400 and a["t"] + 2000 > b["t"]:
            assert bool(a["gear"]) != bool(b["gear"]), (a["t"], b["t"])


def check_blink_rate():
    # Owner 2026-11-19: faster frames must not blink faster. At a 10 ms round trip each phase still stays >= 160 ms.
    _, fs, err = frames("--seconds", "6", "--rtt", "10", "--in-flight", "32", "--pipeline", "--layout", "split", "--canvas", "120x72",
                        "--handles", "31,32", "--palette", "3,4,3,4,3,4,4", "--backs", "fill", "--flash-ms", "0", "--shift-colour", "4")
    assert "0 timeouts" in err
    over = [f for f in fs if f["rpm"] >= 6400]
    assert len(over) >= 8 and True in [bool(f["gear"]) for f in over] and False in [bool(f["gear"]) for f in over]
    flips = [b["t"] for a, b in zip(fs, fs[1:]) if a["rpm"] >= 6400 and b["rpm"] >= 6400 and bool(a["gear"]) != bool(b["gear"])]
    assert len(flips) >= 2, flips
    assert all(y - x >= 160 for x, y in zip(flips, flips[1:])), flips


def check_value():
    # The live value's reader: told what to read, only with the bar on the HUD and the engine running, and started again when it dies.
    r = run("--draw-parked", "--scene", "band", "--value-demo", "1", "--seconds", "1")
    assert r.returncode == 1 and "MOST open failed" in r.stderr, r.stderr
    assert run("--draw-parked", "--scene", "band", "--value-demo", "7").returncode == 2
    with tempfile.TemporaryDirectory() as tmp:
        log, settings, reader = (os.path.join(tmp, n) for n in ("log", "settings.txt", "reader"))
        with open(settings, "w") as f:
            f.write("sport_bar=1\nalways=1\nhud_value=1\n")
        with open(reader, "w") as f:
            f.write(f"""#!{sys.executable}
import socket, struct, sys, time
log = open({log!r}, "a", buffering=1)
print("argv", *sys.argv[1:], file=log)
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(("127.0.0.1", 0)); s.settimeout(.1)
to = ("127.0.0.1", int(sys.argv[sys.argv.index("--udp-port") + 1])); end = time.monotonic() + 9
s.sendto(struct.pack("=Qiiiiii", 0, -1, -1, -1, -1, 0, 0), to)
while time.monotonic() < end:
    s.sendto(struct.pack("=IiiiQ", 0x56414C31, 1, 0, 1, int(time.monotonic() * 1000)), to)
    try: d = s.recv(64)
    except TimeoutError: continue
    except ConnectionError: continue
    m, revs, kind, _ = struct.unpack("=Iiii", d); print("want", time.monotonic(), revs, kind, file=log)
    if m != 0x574E5431: print("bad", file=log)
""")
        os.chmod(reader, 0o755)
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
            probe.bind(("127.0.0.1", 0))
            port = probe.getsockname()[1]
        p = subprocess.Popen([WORKER + "-up", "--draw-live", "--scene", "band", "--pipeline", "--udp-port", str(port), "--settings", settings, "--collector", reader,
                              "--host", "127.0.0.1", "--seconds", "16"], stderr=subprocess.DEVNULL)
        t0, back = time.monotonic(), []

        def at(a, b):
            return {tuple(map(int, l.split()[2:])) for l in open(log) if l.startswith("want") and a < float(l.split()[1]) - t0 < b}

        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as cds:
            cds.settimeout(.05)
            while (t := time.monotonic() - t0) < 14:
                rpm, gear = (900, 5) if t < 3 else (0, 5) if t < 4.5 else (900, 3) if t < 6 else (None, 5)   # drives; engine off; P; CDS silent
                if rpm is not None:
                    cds.sendto(struct.pack("=Qiiiiii", int(time.monotonic() * 1000), rpm, -1, gear, 3, 1, 0), ("127.0.0.1", port))
                try:
                    back.append(struct.unpack("=IiiiQ", cds.recv(64)))
                except (TimeoutError, ConnectionError):
                    pass
                time.sleep(.05)
        p.wait(30)
        lines = open(log).read().splitlines()
        argv = [l for l in lines if l.startswith("argv")]
        assert "--on-demand" in argv[0] and "--gear" not in argv[0] and "bad" not in lines, argv
        assert at(2, 3) == {(0, 1)}, at(2, 3)
        assert at(3.7, 4.5) == {(0, 0)}, at(3.7, 4.5)
        assert at(5.2, 6) == {(0, 0)}, at(5.2, 6)
        assert at(8.2, 9) and all(revs == 1 for revs, _ in at(8.2, 9)), at(8.2, 9)
        assert len(argv) == 2, argv                                          # it ended after 9 s and was started again 2 s later
        assert back and all(b[0] == 0x56414C31 and b[1:3] == (1, 0) for b in back) and len(back) < 12, back
        assert {b[3] for b in back[1:]} == {1}, back                         # "not on this car", for the menu


def check_dump():
    head, fs, err = frames("--seconds", "10", "--rtt", "10")
    assert head["handles"] == [5, 6] and head["canvas"] == [120, 72]   # the split layout on 82/02 31/32's size
    assert "0 timeouts" in err
    assert len(fs) > 80, len(fs)                 # about 11 fps at a 10 ms round trip
    hidden = None
    for f in fs:
        calls = f["calls"]
        assert 0 < len(calls) <= 48
        first, last = calls[0], calls[-1]
        assert first.startswith("220:"), first   # clear the hidden image
        assert last.startswith("20E:"), last     # then switch to it
        h = int(first[4:8], 16)
        assert h in (5, 6)
        assert h != hidden                       # the buffers alternate
        hidden = h
        for c in calls:
            fkt, payload = c.split(":")
            b = bytes.fromhex(payload)
            assert fkt in ("220", "21B", "21D", "20E"), c
            if fkt == "21D":
                assert b[4] == 3 and len(b) == 4 * b[5] + 6
            if fkt != "20E":
                assert int.from_bytes(b[:2], "big") == h
    # The pull reaches the shift point, so some frames light every field (no unlit colour; the split layout merges
    # the fields into a few polygons), and the flash's off phase uses only unlit colours.
    off = {head["palette"][i] for i in (0, 2, 4)}
    def colours(f):
        return {int(c[8:10], 16) for c in f["calls"] if c.startswith("21B:")}
    assert any(f["rpm"] >= 7000 and not (colours(f) & off) for f in fs)
    assert any(colours(f) - {head["palette"][6]} == off for f in fs if f["rpm"] >= 6395)   # the flash starts at 6,400 (ink: gear, RPM)
    _, fs_static, _ = frames("--seconds", "10", "--rtt", "10", "--static-handle", "7")
    assert len(fs_static) > len(fs)


def check_story():
    r = run("--dump", "--trace", "drive", "--rtt", "10")
    assert r.returncode == 0, r.stderr
    lines = [json.loads(x) for x in r.stdout.splitlines()][1:]
    events = [x for x in lines if "event" in x]
    frames_ = [x for x in lines if "calls" in x]
    assert len(events) == 12
    assert {f["scene"] for f in frames_} == {"rpm", "none"}

    def scenes_between(a, b):
        return {f["scene"] for f in frames_ if a <= f["t"] < b}
    assert scenes_between(0, 14000) == set()            # Comfort: we draw nothing
    assert "rpm" in scenes_between(14000, 30000)        # Sport, Sport+
    assert scenes_between(48000, 58000) == {"rpm"}     # Always, also after Comfort
    assert scenes_between(58000, 64000) == {"none"}    # factory navigation owns the HUD
    assert scenes_between(68100, 100000) <= {"none"}   # Always off in Comfort, Eco Pro, Sport Bar off
    assert "rpm" in scenes_between(100000, 118000)     # Sport Bar on again in Sport+
    assert all("nav" not in e["settings"] for e in events)   # Navigation lives on the feature/nav branch
    # The scene changes only on an event: no switching back and forth on its own.
    ev_t = [e["t"] for e in events]
    last_scene, since = None, 0
    for f in frames_:
        if f["scene"] != last_scene:
            assert last_scene is None or any(since <= t <= f["t"] for t in ev_t), (since, f["t"], f["scene"])
            last_scene, since = f["scene"], f["t"]


def check_car_modes_without_dsi():
    r = run("--get-size")
    assert r.returncode == 1 and "MOST open failed: -3" in r.stderr, r.stderr
    r = run("--draw-live")
    assert r.returncode == 2                     # --udp-port is required
    r = run("--draw-parked", "--any-gear")
    assert r.returncode == 2                     # --any-gear (hud-refresh Step 0b) only with --draw-live
    r = run("--draw-live", "--udp-port", "42999", "--seconds", "1", "--any-gear")
    assert r.returncode == 1 and "MOST open failed" in r.stderr, r.stderr   # parsed (last, no value); no DSI here
    r = run("--draw-parked", "--scene", "band", "--seconds", "1")
    assert r.returncode == 1 and "MOST open failed" in r.stderr, r.stderr   # the colour M band: parsed; no DSI here
    r = run("--draw-parked", "--scene", "band", "--part-bytes", "438", "--seconds", "1")
    assert r.returncode == 1 and "MOST open failed" in r.stderr, r.stderr
    r = run("--draw-parked", "--scene", "band", "--smooth", "3", "--seconds", "1")
    assert r.returncode == 1 and "MOST open failed" in r.stderr, r.stderr
    r = run("--draw-parked", "--scene", "band", "--smooth", "4", "--seconds", "1")
    assert r.returncode == 2                     # levels 1..3
    r = run("--draw-parked", "--scene", "band", "--part-bytes", "100", "--seconds", "1")
    assert r.returncode == 2
    r = run("--palette", "1,2,3", "--dump")
    assert r.returncode == 2
    r = run("--bitmap-card", "--bitmap-hdr", "0101", "--seconds", "1")
    assert r.returncode == 2                     # the header is 4 bytes, 8 hex digits
    r = run("--bitmap-card", "--bitmap-hdr", "01010100", "--canvas", "120x72", "--seconds", "1")
    assert r.returncode == 1 and "MOST open failed" in r.stderr, r.stderr   # parsed; no DSI here


def check_camera():
    # Speed-camera alert (owner 2026-11-19): from 500 m before the camera to 50 m after it; the whole picture without the bar
    # (redrawn every 10 m: the distance bar), with the bar a badge and the limit in the revs' place; the camera in the red.
    _, fs, err = frames("--scene", "cam", "--rtt", "260", "--in-flight", "32", "--pipeline", "--layout", "split",
                        "--canvas", "120x72", "--handles", "31,32", "--palette", "3,4,3,4,3,4,4", "--red", "9")
    assert "0 timeouts" in err
    whole = [f for f in fs if f["t"] < 30000 and len(f["calls"]) > 4]
    assert 40 <= len(whole) <= 60 and all(len(f["calls"]) <= 16 for f in whole), [len(f["calls"]) for f in whole]
    first, last = whole[0]["t"], whole[-1]["t"]
    assert 3900 <= first <= 4300 and 23800 <= last <= 24300, (first, last)   # 600 m -> 500 m at 25 m/s: 4 s; at it: 24 s
    gone = [f["t"] for f in fs if 24300 < f["t"] < 30000 and f["calls"][0].startswith("220:")]
    assert gone and 25800 <= gone[0] <= 26300, gone                              # 50 m past: cleared
    assert all(any(c == "21B:%04x09" % int(f["calls"][0][4:8], 16) for c in f["calls"]) for f in whole)
    bar = [f for f in fs if 30000 <= f["t"] < 60000 and f["scene"] == "rpm"]
    badge = [f for f in bar if any(c.endswith("09") and c.startswith("21B:") for c in f["calls"])]
    assert badge and all(len(f["calls"]) <= 20 for f in badge)
    assert any(f["t"] > 56000 or not any(c.startswith("21B:") and c.endswith("09") for c in f["calls"]) for f in bar[-1:])
    # Orange camera warning and the 800 m Warning distance (iDrive menu, owner 2026-11-20), from settings.txt
    with tempfile.NamedTemporaryFile("w", suffix=".txt", delete=False) as t:
        t.write("cam_dist=800\ncam_orange=1\n")
    try:
        head, fs, err = frames("--scene", "cam", "--rtt", "260", "--in-flight", "32", "--pipeline", "--layout", "split",
                               "--canvas", "120x72", "--handles", "31,32", "--palette", "3,4,3,4,3,4,4",
                               "--settings", t.name)
    finally:
        os.unlink(t.name)
    assert head["cam_dist"] == 800 and head["cam_ink"] == 5 and "0 timeouts" in err
    pass_ms = (800 + 180) * 40                               # 39.2 s a pass at 25 m/s, from 900 m to 80 m past
    whole = [f for f in fs if f["t"] < pass_ms and len(f["calls"]) > 4]
    first, last = whole[0]["t"], whole[-1]["t"]
    assert 3900 <= first <= 4300 and 35800 <= last <= 36300, (first, last)   # 900 m -> 800 m: 4 s; at it: 36 s
    assert all(any(c == "21B:%04x05" % int(f["calls"][0][4:8], 16) for c in f["calls"]) for f in whole)


if __name__ == "__main__":
    check_gear_blink()
    check_blink_rate()
    check_dump()
    check_story()
    check_car_modes_without_dsi()
    check_camera()
    check_value()
    print("hud worker tests passed")
    sys.exit(0)
