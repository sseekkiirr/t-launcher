import os
import subprocess
import sys

def run(*args):
    if sys.platform == "win32" and args[0] == "build/terminal":
        # Do not redirect the terminal's own console to the runner log.
        try:
            result = subprocess.run(args, creationflags=subprocess.CREATE_NEW_CONSOLE, timeout=65)
        except subprocess.TimeoutExpired:
            result = subprocess.CompletedProcess(args,124)
        text = ""
    else:
        result = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=210)
        text = result.stdout.decode(errors='replace').replace('\0','')
    print(text)
    if result.returncode:
        trace = ''
        if os.path.exists('terminal-check.log'):
            with open('terminal-check.log',encoding='utf8') as log:
                trace = log.read()
        print(f'::error::{args[0]} exit={result.returncode} {trace} ' + ' '.join(text.splitlines())[:700])
        sys.exit(1)

if sys.platform == 'win32':
    run('pwsh','-File','qt/wsl.ps1')
elif sys.platform == 'darwin':
    run('brew','install','nano','htop','vim')
    prefix = subprocess.check_output(['brew','--prefix'],text=True).strip()
    os.environ['PATH'] = ':'.join(prefix+'/opt/'+x+'/bin' for x in ('nano','vim','htop'))+':'+os.environ['PATH']
    os.environ['SHELL'] = '/bin/bash'
if sys.platform == 'darwin':
    run('build/terminal','--exec','/bin/bash','--noprofile','--norc','-i')
else:
    run('build/terminal')

run("build/terminal", "--ui-check")
run("build/terminal", "--safety-check")
run("build/terminal", "--group-check")
run("build/terminal", "--layout-check")
run("build/terminal", "--transfer-view-check")
run("build/terminal", "--migration-check")
