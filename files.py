import sys, os, json, shutil, tempfile
action, folder, src, name, replace = json.loads(sys.stdin.read())
folder = os.path.realpath(os.path.expanduser(folder or '~'))
def check(name):
    if not name or name in ('.','..') or os.path.basename(name)!=name:
        raise ValueError('Недопустимое имя')
def remove(path):
    if os.path.islink(path) or not os.path.isdir(path): os.unlink(path)
    else: shutil.rmtree(path)
if action=='list':
    with os.scandir(folder) as entries:
        print(json.dumps(dict(path=folder,parent=os.path.dirname(folder),items=[
            dict(name=e.name,dir=e.is_dir(),path=e.path) for e in entries])))
else:
    check(name)
    target=os.path.join(folder,name)
    if action=='delete': remove(target)
    else: raise ValueError(action)
    print('{}')
