"""Run under isolated Xvfb with an installed Linux launcher and Openbox/xdotool."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

binary = str(Path(sys.argv[1]).resolve())

def command(*args):
    return subprocess.check_output(args, text=True, timeout=10).strip()

with tempfile.TemporaryDirectory(prefix='tl-restart-') as folder:
    root = Path(folder)
    profile = root/'data/t-launcher-qt'
    profile.mkdir(parents=True)
    (profile/'projects.json').write_text(json.dumps({
        'projects': [{'id': 'local', 'name': 'Restart test', 'folder': folder}],
        'cards': [], 'active': 'local',
    }))
    env = dict(os.environ, HOME=folder, XDG_DATA_HOME=str(root/'data'),
               XDG_CONFIG_HOME=str(root/'config'), SHELL='/bin/bash', QT_QPA_PLATFORM='xcb')
    with (root/'wm.log').open('w+') as wm_log, (root/'app.log').open('w+') as app_log:
        wm = subprocess.Popen(['openbox'], stdout=wm_log, stderr=wm_log)
        proc = None
        def workspace(proc):
            deadline = time.monotonic()+12
            window = None
            while time.monotonic()<deadline:
                found = subprocess.run(['xdotool', 'search', '--onlyvisible', '--pid', str(proc.pid)],
                                       text=True, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
                if found.returncode == 0:
                    for candidate in found.stdout.split():
                        if command('xdotool', 'getwindowname', candidate) == 't-launcher':
                            window = candidate
                            break
                if window:
                    break
                assert proc.poll() is None, f'Application exited {proc.returncode}'
                time.sleep(0.05)
            assert window, 'Workspace failed to open: '+app_log.read()
            return window

        try:
            time.sleep(0.5)
            for iteration in range(10):
                proc = subprocess.Popen([binary], env=env, stdout=app_log, stderr=app_log)
                window = workspace(proc)
                assert command('ps', '-p', str(proc.pid), '-o', 'comm=') == 't-launcher'
                subprocess.run(['xdotool', 'windowactivate', '--sync', window], check=True, timeout=10)
                subprocess.run(['xdotool', 'key', '--clearmodifiers', 'alt+F4'], check=True, timeout=10)
                assert proc.wait(timeout=20) == 0
                assert not (profile/'transfers.lock').exists(), 'Profile lock survived close'
                print(f'Alt+F4/reopen {iteration+1}: passed', flush=True)
            proc = subprocess.Popen([binary], env=env, stdout=app_log, stderr=app_log)
            workspace(proc)
            lock = profile/'transfers.lock'
            assert lock.exists(), 'Crash test never acquired lock'
            proc.kill()
            proc.wait(timeout=10)
            proc = subprocess.Popen([binary], env=env, stdout=app_log, stderr=app_log)
            window = workspace(proc)
            assert lock.read_text().splitlines()[:1] == [str(proc.pid)], 'Dead owner blocks restart'
            subprocess.run(['xdotool', 'windowactivate', '--sync', window], check=True, timeout=10)
            subprocess.run(['xdotool', 'key', '--clearmodifiers', 'alt+F4'], check=True, timeout=10)
            assert proc.wait(timeout=20) == 0
            assert not lock.exists(), 'Recovered instance left a lock'
            print('Stale lock after SIGKILL: recovered and reopened', flush=True)
        except Exception:
            app_log.flush()
            app_log.seek(0)
            print(app_log.read(), file=sys.stderr)
            raise
        finally:
            if proc and proc.poll() is None:
                proc.kill()
                proc.wait(timeout=10)
            wm.terminate()
            wm.wait(timeout=10)
