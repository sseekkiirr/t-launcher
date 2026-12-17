import os
import subprocess
import sys

def run(*args):
    result = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=210)
    text = result.stdout.decode(errors='replace').replace('\0','')
    print(text)
    if result.returncode:
        errors = [s for s in text.splitlines() if 'error' in s.lower()]
        print('::error::' + ' '.join((errors + text.splitlines()[:6]) if errors else text.splitlines()[-10:])[:1200])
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
