#!/usr/bin/env python3
"""Windows Debug client/server smoke for the flail and the Flail Brute.

Launches the real server and SDL/OpenGL client from build-v4, turns the nearest invasion bot into a
Flail Brute with the debug-only ib_test_flail command, captures it whirling and striking, kills it as
the client, walks the client onto the dropped flail, equips it and swings it with real mouse input.
"""
import ctypes, json, os, re, socket, subprocess, time
from ctypes import wintypes
from pathlib import Path
from PIL import ImageGrab

R = Path(__file__).resolve().parents[1]
B = R / 'build-v4'
OUT = R / 'design/flail/runtime-smoke'
OUT.mkdir(parents=True, exist_ok=True)
WORK = B / 'flail-runtime-windows'
WORK.mkdir(parents=True, exist_ok=True)
processes, logs, transcript, frames = [], [], [], []
s = None
u32 = ctypes.windll.user32


def port(kind):
    q = socket.socket(type=kind)
    q.bind(('127.0.0.1', 0))
    v = q.getsockname()[1]
    q.close()
    return v


def launch(name, exe, commands):
    home = WORK / name
    home.mkdir(exist_ok=True)
    env = dict(os.environ, HOME=str(home), SDL_AUDIODRIVER='dummy', SDL_VIDEO_WINDOW_POS='40,40')
    env['PATH'] = str(B) + ';C:/msys64/mingw64/bin;' + env.get('PATH', '')
    f = open(WORK / (name + '.log'), 'w', encoding='utf8')
    logs.append(f)
    p = subprocess.Popen([str(exe), commands], cwd=R, env=env, stdout=f, stderr=subprocess.STDOUT)
    processes.append(p)
    return p


def hwnd_for_pid(pid):
    found = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def cb(hwnd, lparam):
        value = wintypes.DWORD()
        u32.GetWindowThreadProcessId(hwnd, ctypes.byref(value))
        if value.value == pid and u32.IsWindowVisible(hwnd):
            found.append(hwnd)
        return True

    u32.EnumWindows(cb, 0)
    return found[0] if found else None


def capture(hwnd, name):
    im = ImageGrab.grab(window=hwnd)
    path = OUT / (name + '.png')
    im.save(path)
    frames.append(path.name)
    return path


def mouse(down):
    u32.mouse_event(0x0002 if down else 0x0004, 0, 0, 0, 0)


game_port = port(socket.SOCK_DGRAM)
econ_port = port(socket.SOCK_STREAM)
try:
    server = launch('server', B / 'ninslash_srv.exe',
                    f'exec cfg/invasion2.cfg; sv_mapgen_random_seed 0; sv_mapgen_seed 42817; sv_register 0; sv_port {game_port}; '
                    f'ec_port {econ_port}; ec_bindaddr 127.0.0.1; ec_password local-v5-qa; sv_mapgen_level 3; '
                    'sv_invasion_use_checkpoint 0; sv_pve_roguelite 0; sv_pve_contracts 0; sv_survivalmode 0; sv_pve_choice_time 3; debug 1')
    end = time.monotonic() + 25
    while s is None:
        try:
            s = socket.create_connection(('127.0.0.1', econ_port), timeout=1)
        except OSError:
            if time.monotonic() > end or server.poll() is not None:
                raise RuntimeError('server did not start')
            time.sleep(.2)
    s.settimeout(.015)

    def drain():
        out = b''
        while True:
            try:
                v = s.recv(65536)
                if not v:
                    raise RuntimeError('econ closed')
                out += v
            except socket.timeout:
                break
        text = out.decode(errors='replace').replace('\x00', '')
        transcript.append(text)
        return text

    drain()
    s.sendall(b'local-v5-qa\n')
    time.sleep(.2)
    assert 'Authentication successful' in drain()
    serial = [0]

    def cmd(text, wait=.12):
        serial[0] += 1
        mark = f'__V5_ACK_{serial[0]}'
        s.sendall((text + '; echo ' + mark + '\n').encode())
        out = ''
        end = time.monotonic() + 30
        while '[Console]: ' + mark not in out:
            out += drain()
            if time.monotonic() > end:
                raise RuntimeError('unacknowledged ' + text)
        time.sleep(wait)
        return out + drain()

    def flail(mode, wait=.12):
        return re.findall(r'flail(?:brute|pickup|client)[ =][^\n]*', cmd(f'ib_test_flail {mode} 0', wait))

    client = launch('client', B / 'ninslash.exe',
                    f'cl_cpu_throttle 0; gfx_fullscreen 0; gfx_borderless 0; gfx_screen_width 1280; gfx_screen_height 800; '
                    f'gfx_refresh_rate 60; snd_enable 0; player_name FlailQA; connect 127.0.0.1:{game_port}')
    end = time.monotonic() + 40
    while 'client=0 health=' not in cmd('ib_test_state', .3):
        if client.poll() is not None or time.monotonic() > end:
            raise RuntimeError('client did not enter game')
    hwnd = None
    end = time.monotonic() + 15
    while hwnd is None and time.monotonic() < end:
        hwnd = hwnd_for_pid(client.pid)
        time.sleep(.1)
    if hwnd is None:
        raise RuntimeError('client window not found')

    # Invasion bots arrive over the first seconds of the level.
    end = time.monotonic() + 40
    while True:
        made = flail(0, .5)
        if any(m.startswith('flailbrute') for m in made):
            break
        if time.monotonic() > end:
            raise RuntimeError('no bot to turn into a flail brute: %r' % made)
        time.sleep(1)
    states = {'brute': made}

    # Free AI: it closes in, whirls and lets go when the ball would reach the client.
    charges = []
    for i in range(30):
        cmd('ib_test_refill', 0)
        capture(hwnd, f'brute-{i:02d}')
        state = flail(9, 0)
        states['brute'] += state
        charges += [int(c) for c in re.findall(r'flailbrute hp=\d+ charge=(\d+)', ' '.join(state))]
        time.sleep(.12)
    assert max(charges) > 0 and 0 in charges, charges

    after = flail(1, .8)
    capture(hwnd, 'brute-killed')
    states['drop'] = after
    # Other brutes may have spawned meanwhile (still spawn-protected); the killed one must drop its flail.
    assert any(m.startswith('flailpickup') for m in after), after

    flail(2, .6)
    cmd('ib_test_refill', 0)
    states['pick'] = flail(3, .6)
    assert any('owns=1 active=1' in m for m in states['pick']), states['pick']
    for i in range(4):
        cmd('ib_test_refill', 0)
        capture(hwnd, f'held-idle-{i}')
        time.sleep(.15)

    # Real input: hold to whirl, release to throw the ball. Windows only hands focus over to a
    # process that just produced input, hence the Alt tap.
    fg_thread = u32.GetWindowThreadProcessId(u32.GetForegroundWindow(), None)
    me = ctypes.windll.kernel32.GetCurrentThreadId()
    u32.AttachThreadInput(me, fg_thread, True)
    u32.keybd_event(0x12, 0, 0, 0)
    u32.ShowWindow(hwnd, 6)
    u32.ShowWindow(hwnd, 9)
    u32.BringWindowToTop(hwnd)
    u32.SetForegroundWindow(hwnd)
    u32.SwitchToThisWindow(hwnd, True)
    u32.keybd_event(0x12, 0, 2, 0)
    u32.AttachThreadInput(me, fg_thread, False)
    rect = wintypes.RECT()
    u32.GetWindowRect(hwnd, ctypes.byref(rect))
    u32.SetCursorPos((rect.left + rect.right) // 2 + 200, (rect.top + rect.bottom) // 2)
    time.sleep(.5)
    focused = u32.GetForegroundWindow() == hwnd
    swing = []
    for attempt in range(3):
        cmd('ib_test_refill', 0)
        mouse(True)
        for i in range(8):
            time.sleep(.12)
            capture(hwnd, f'held-whirl-{attempt}-{i}')
            swing += flail(9, 0)
        mouse(False)
        for i in range(10):
            capture(hwnd, f'held-strike-{attempt}-{i}')
            time.sleep(.02)
        time.sleep(1)
    for i in range(4):
        cmd('ib_test_refill', 0)
        capture(hwnd, f'rest-{i}')
        time.sleep(.3)
    states['swing'] = swing
    player_charges = [int(c) for c in re.findall(r'charge=(\d+)', ' '.join(m for m in swing if m.startswith('flailclient')))]
    assert server.poll() is None and client.poll() is None
    report = {'status': 'PASS', 'environment': 'Windows Debug server + SDL/OpenGL client from build-v4', 'frames': frames,
              'brute_charges': charges, 'player_charges': player_charges, 'client_focused': focused, 'states': states}
    (OUT / 'report.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf8')
    print('FLAIL WINDOWS SMOKE PASS:', len(frames), 'frames; focused:', focused, 'player charge seen:', max(player_charges or [0]))
finally:
    mouse(False)
    if s:
        try:
            s.sendall(b'shutdown\n')
            time.sleep(.2)
        except Exception:
            pass
        s.close()
    for p in reversed(processes):
        if p.poll() is None:
            p.terminate()
        try:
            p.wait(timeout=5)
        except subprocess.TimeoutExpired:
            p.kill()
            p.wait()
    for f in logs:
        f.close()
    (WORK / 'console-transcript.txt').write_text(''.join(transcript), encoding='utf8')
