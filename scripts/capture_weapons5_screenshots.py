#!/usr/bin/env python3
"""Capture live 720p OpenGL screenshots of all 5 new special static weapons."""
import os
import shutil
import socket
import subprocess
import time
from pathlib import Path

import imageio_ffmpeg

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build-v4"
WORK = BUILD / "weapons5-capture"
BIN_DIR = WORK / "bin"
OUT_DIR = ROOT / "deliverables" / "weapons5_screenshots"
WORK.mkdir(parents=True, exist_ok=True)
BIN_DIR.mkdir(parents=True, exist_ok=True)
OUT_DIR.mkdir(parents=True, exist_ok=True)

WEAPONS = [
    ("spiked_bat", 5),
    ("saw_launcher", 6),
    ("boomerang", 2),
    ("cryo", 4),
    ("harpoon", 3),
]

processes = []
logs = []
econ = None


def ensure_ffmpeg():
    dst = BIN_DIR / "ffmpeg.exe"
    if not dst.exists():
        shutil.copy2(Path(imageio_ffmpeg.get_ffmpeg_exe()), dst)
    return BIN_DIR


def free_port(kind):
    q = socket.socket(type=kind)
    q.bind(("127.0.0.1", 0))
    v = q.getsockname()[1]
    q.close()
    return v


def launch(name, exe, commands, home_dir=None, extra_path=None):
    home = home_dir if home_dir is not None else (WORK / name)
    home.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, HOME=str(home), APPDATA=str(home), SDL_AUDIODRIVER="dummy", SDL_VIDEO_WINDOW_POS="40,40")
    parts = [str(BUILD), "C:/msys64/mingw64/bin"]
    if extra_path:
        parts.insert(0, str(extra_path))
    env["PATH"] = ";".join(parts) + ";" + env.get("PATH", "")
    f = open(WORK / (name + ".log"), "w", encoding="utf8")
    logs.append(f)
    p = subprocess.Popen([str(exe), commands], cwd=ROOT, env=env, stdout=f, stderr=subprocess.STDOUT)
    processes.append(p)
    return p


def main():
    global econ
    ffmpeg_dir = ensure_ffmpeg()
    client_home = WORK / "client"
    if client_home.exists():
        shutil.rmtree(client_home, ignore_errors=True)
    client_home.mkdir(parents=True, exist_ok=True)

    game_port = free_port(socket.SOCK_DGRAM)
    econ_port = free_port(socket.SOCK_STREAM)

    try:
        server = launch(
            "server",
            BUILD / "ninslash_srv.exe",
            f"exec cfg/invasion2.cfg; sv_mapgen_random_seed 0; sv_mapgen_seed 42817; sv_register 0; "
            f"sv_port {game_port}; ec_port {econ_port}; ec_bindaddr 127.0.0.1; ec_password w5-test; "
            f"sv_mapgen_level 4; sv_invasion_use_checkpoint 0; sv_pve_roguelite 0; sv_pve_contracts 0; "
            f"sv_survivalmode 0; sv_pve_choice_time 2; debug 1",
        )

        deadline = time.monotonic() + 25
        while econ is None:
            try:
                econ = socket.create_connection(("127.0.0.1", econ_port), timeout=1)
            except OSError:
                if time.monotonic() > deadline or server.poll() is not None:
                    raise RuntimeError("server did not start")
                time.sleep(0.2)
        econ.settimeout(0.015)

        def drain():
            out = b""
            while True:
                try:
                    v = econ.recv(65536)
                    if not v:
                        raise RuntimeError("econ closed")
                    out += v
                except socket.timeout:
                    break
            return out.decode(errors="replace").replace("\x00", "")

        drain()
        econ.sendall(b"w5-test\n")
        time.sleep(0.2)
        assert "Authentication successful" in drain()
        serial = [0]

        def cmd(text, wait=0.08):
            serial[0] += 1
            mark = f"__ACK_{serial[0]}"
            econ.sendall((text + "; echo " + mark + "\n").encode())
            out = ""
            end = time.monotonic() + 20
            while "[Console]: " + mark not in out:
                out += drain()
                if time.monotonic() > end:
                    raise RuntimeError("unacknowledged: " + text)
            if wait > 0:
                time.sleep(wait)
            return out + drain()

        client = launch(
            "client",
            BUILD / "ninslash.exe",
            f"cl_cpu_throttle 0; gfx_fullscreen 0; gfx_borderless 0; gfx_screen_width 1280; gfx_screen_height 720; "
            f"snd_enable 0; cl_languagefile languages/simplified_chinese.txt; "
            f"player_name Ninja; live_video weapons5_raw 20; connect 127.0.0.1:{game_port}",
            home_dir=client_home,
            extra_path=ffmpeg_dir,
        )

        end = time.monotonic() + 40
        while True:
            st = cmd("ib_test_state", 0.25)
            if "client=0 health=" in st:
                break
            if client.poll() is not None or time.monotonic() > end:
                raise RuntimeError("client did not enter game")

        time.sleep(1.0)
        marks = []
        t_start = time.monotonic()

        for name, carrier_id in WEAPONS:
            cmd("ib_test_refill", 0.05)
            cmd(f"weapon_spawn 0 official:static:{name}", 0.1)
            cmd(f"ib_test_carrier {carrier_id} 0 0", 0.15)
            t_mid = time.monotonic() - t_start + 1.4
            marks.append((name, t_mid))
            for _ in range(3):
                cmd("ib_test_refill", 0.05)
                time.sleep(0.9)
            print(f"Captured {name} (carrier {carrier_id})")

        cmd("kick 0 done", 0.4)
        try:
            client.wait(timeout=15)
        except subprocess.TimeoutExpired:
            client.terminate()
            client.wait(timeout=5)
        if server.poll() is None:
            server.terminate()
            server.wait(timeout=5)

        videos = sorted(client_home.rglob("weapons5_raw.mp4"), key=lambda p: p.stat().st_mtime, reverse=True)
        if not videos:
            raise RuntimeError("weapons5_raw.mp4 not generated")
        raw_mp4 = videos[0]
        ff = imageio_ffmpeg.get_ffmpeg_exe()
        for name, ts in marks:
            out_png = OUT_DIR / f"{name}.png"
            subprocess.run(
                [ff, "-y", "-ss", f"{ts:.2f}", "-i", str(raw_mp4), "-frames:v", "1", str(out_png)],
                check=True,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            print("Saved", out_png)
    finally:
        if econ:
            try:
                econ.close()
            except Exception:
                pass
        for p in processes:
            if p.poll() is None:
                p.terminate()
                try:
                    p.wait(timeout=4)
                except subprocess.TimeoutExpired:
                    p.kill()
        for f in logs:
            f.close()


if __name__ == "__main__":
    main()
