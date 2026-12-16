"""Offline regression using a supplied installed-state copy and signed test repository."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

parser = argparse.ArgumentParser()
for name in ('publisher', 'setup', 'limited', 'database', 'python', 'spkg'):
    parser.add_argument('--' + name, type=Path, required=True)
args = parser.parse_args()
spec = importlib.util.spec_from_file_location('publisher', args.publisher)
publisher = importlib.util.module_from_spec(spec)
spec.loader.exec_module(publisher)

with tempfile.TemporaryDirectory() as folder:
    base = Path(folder)
    root, repo = base / 'root', base / 'repo'
    key = Ed25519PrivateKey.generate()
    pem = base / 'key.pem'
    pem.write_bytes(key.private_bytes(serialization.Encoding.PEM,
                    serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    (root / 'etc/setup/repos').mkdir(parents=True)
    (root / 'etc/setup/keys').mkdir()
    (root / 'etc/setup/keys/test.pub').write_text(key.public_key().public_bytes(
        serialization.Encoding.Raw, serialization.PublicFormat.Raw).hex())
    (root / 'etc/setup/repos/test.json').write_text(json.dumps(dict(
        id='test', url=repo.as_uri(), key='test', prefix='', priority=100,
        official=True, enabled=True, min_generation=1)))
    publisher.publish(argparse.Namespace(repo=repo, id='test', key=pem,
                      generation=1, ttl=86400, packages=[args.spkg]))
    db = root / 'var/lib/setup/installed.json'
    db.parent.mkdir(parents=True)
    shutil.copyfile(args.database, db)
    system = root / 'bin/python3'
    system.parent.mkdir()
    shutil.copyfile(args.python, system)
    extra = root / 'bin/python3-glibc'
    txn = db.parent / 'txn'
    original = db.read_bytes()
    assert len(original) < 4194304

    def run(command, expected=0, stop=None, binary=args.setup):
        env = os.environ.copy()
        env.pop('SETUP_TEST_STOP_AFTER', None)
        if stop is not None:
            env['SETUP_TEST_STOP_AFTER'] = str(stop)
        result = subprocess.run([binary.resolve(), '--root', root, '--yes', *command.split()],
                                text=True, capture_output=True, env=env)
        print(command, result.returncode, db.stat().st_size, flush=True)
        assert result.returncode == expected, result.stderr[-500:]
        assert system.read_bytes() == args.python.read_bytes()
        return result

    run('ls --installed')
    run('update')
    reject = run('install python-glibc', 1, binary=args.limited)
    assert 'installed database needs' in reject.stderr, reject.stderr[-500:]
    assert not txn.exists() and not extra.exists() and db.read_bytes() == original
    run('install python-glibc')
    large = db.read_bytes()
    assert len(large) > 4194304 and extra.exists()
    assert 'python-glibc' in run('ls --installed').stdout
    run('update')
    run('reinstall python-glibc')
    large = db.read_bytes()
    run('remove python-glibc', 99, stop=2)
    assert (txn / 'old.db').read_bytes() == large
    run('recover')
    assert db.read_bytes() == large and extra.exists() and not txn.exists()
    run('verify python-glibc')
    run('remove python-glibc')
    assert 'python-glibc' not in run('ls --installed').stdout and not extra.exists()
    print('PASS state preflight, install, refresh, reinstall, recovery and removal')
