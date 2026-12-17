import asyncio, json, os, pathlib, runpy, statistics, subprocess, tempfile, time
import psutil, shutil

assert os.environ.get('GITHUB_ACTIONS') == 'true'
fixture = runpy.run_path('packaging/loopback.py')
loopback = 'runner@127.0.0.1'

class Bench:
    async def session(self, proc):
        self.stage = "server: " + str(proc.command)
        assert proc.command == 'probe' and proc.get_terminal_type()
        proc.stdout.write('READY-SSH\n')
        assert (await proc.stdin.readline()).strip() == 'pwd'
        proc.stdout.write('/test-workspace\n')
        self.stage = "connected"
        self.ready.set()
        await self.write.wait()
        proc.stdout.write(''.join(f'\033[32mrow {i} · OK\033[0m\n' for i in range(1000)))
        await proc.stdin.read()
        proc.exit(0)

    async def measure(self, root, port):
        args = ['-F', str(root/'config'), '-i', str(root/'identity'), '-p', str(port), loopback]
        electron = subprocess.check_output(['node','-p','require("electron")'], text=True).strip()
        results = {}
        for i, kind in enumerate(['Qt','Electron','Electron','Qt']):
            self.kind = kind
            self.ready, self.write = asyncio.Event(), asyncio.Event()
            profile = root/str(i)
            profile.mkdir()
            cmd = ['build/terminal', *args, 'probe'] if kind == 'Qt' else [electron,'qt/electron.cjs']
            env = dict(os.environ, TL_PROBE='1', TL_SSH=shutil.which('ssh'), TL_PROFILE=str(profile), TL_ARGS=json.dumps(args))
            start = time.monotonic()
            self.stage = "spawn"
            log = open(profile/'log', 'wb')
            child = psutil.Popen(cmd, env=env, stdout=log, stderr=log)
            try:
                await asyncio.wait_for(self.ready.wait(), 25)
                startup = time.monotonic()-start
                await asyncio.sleep(2)
                def sample():
                    rss = cpu = 0
                    for p in [child, *child.children(recursive=True)]:
                        try:
                            rss += p.memory_info().rss
                            t = p.cpu_times()
                            cpu += t.user + t.system
                        except (psutil.NoSuchProcess,psutil.AccessDenied):
                            continue
                    return rss/1048576, cpu
                idle, before = sample()
                self.write.set()
                await asyncio.sleep(4)
                after, cpu = sample()
                assert child.poll() is None and child.children(recursive=True)
                results.setdefault(kind, []).append([startup,idle,after,cpu-before])
            except Exception as error:
                log.close()
                tail = (profile/'log').read_text(errors='replace')[-900:].replace('\n',' ')
                print(f'::error::{kind} {i} {self.stage} exit={child.poll()} {error!r} {tail}', flush=True)
                raise
            finally:
                log.close()
                tree = child.children(recursive=True) if child.is_running() else []
                for p in [child,*tree]:
                    try: p.kill()
                    except psutil.NoSuchProcess: pass
                psutil.wait_procs([child,*tree],timeout=4)
        lines = ['SSH seconds / idle RSS MiB / RSS after 1000 lines MiB / CPU seconds']
        for kind, samples in results.items():
            lines.append(kind+' '+' / '.join(f'{statistics.mean(x):.2f}' for x in zip(*samples)))
        print('::warning::'+' | '.join(lines))
        with open(os.environ['GITHUB_STEP_SUMMARY'],'a') as f:
            f.write('\n\n'.join(lines)+'\n')

with tempfile.TemporaryDirectory(dir=os.environ['GITHUB_WORKSPACE']) as root:
    asyncio.run(fixture['run'](pathlib.Path(root), Bench()))
