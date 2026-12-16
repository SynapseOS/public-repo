# Проверка реального расширения, stdlib и изоляции окружения
import bz2, ctypes, importlib, io, lzma, os, sqlite3, ssl, sys, sysconfig, zlib
import importlib.util
from pathlib import Path
mode = sys.argv[1]
assert mode in ('host-control','base','venv','wheels','torch') and __debug__
base = Path(sys.argv[2]) if len(sys.argv) == 3 else Path('/usr/lib/python-glibc')
suffix = '.cpython-313-x86_64-linux-gnu.so'
libc = ctypes.CDLL('libc.so.6')
libc.gnu_get_libc_version.restype = ctypes.c_char_p
print(mode, sys.executable, sys.version, libc.gnu_get_libc_version(), ssl.OPENSSL_VERSION, sqlite3.sqlite_version)
assert sysconfig.get_config_var('EXT_SUFFIX') == suffix
assert sysconfig.get_config_var('SOABI') == suffix[1:-3]
if mode != 'host-control':
    if mode == 'base':
        assert Path(sys.executable) == base / 'bin/python3.13'
        assert importlib.util.find_spec('pip') is None
    else:
        assert Path(sys.executable).parent == Path(sys.prefix) / 'bin'
    assert Path(sys.base_prefix) == base and (Path(sys.prefix) == base) == (mode == 'base')
    assert sysconfig.get_config_var('Py_ENABLE_SHARED') == 1
    assert (Path(sysconfig.get_path('include')) / 'Python.h').is_file()
    for name in ('_ssl', '_sqlite3', '_ctypes', 'zlib', '_bz2', '_lzma'):
        path = Path(importlib.import_module(name).__file__)
        assert path.parent == base/'lib/python3.13/lib-dynload' and path.name.endswith(suffix)
sys.path.insert(0, str(Path(__file__).resolve().parent))
import _synprobe
assert _synprobe.answer() == 42
for codec in zlib, bz2, lzma:
    assert codec.decompress(codec.compress(b'SynapseOS')) == b'SynapseOS'
with sqlite3.connect(':memory:') as db:
    assert db.execute('select 40 + 2').fetchone() == (42,)
assert ssl.create_default_context().check_hostname
if mode in ('venv', 'wheels', 'torch'):
    import pip
    assert Path(pip.__file__).is_relative_to(sys.prefix)
if mode == 'wheels':
    from PIL import Image
    from cryptography.hazmat.primitives.ciphers.aead import AESGCM
    buf = io.BytesIO()
    img = Image.new('RGB', (2, 2), (3, 5, 7))
    img.save(buf, format='PNG')
    buf.seek(0)
    assert Image.open(buf).tobytes() == img.tobytes()
    aes = AESGCM(AESGCM.generate_key(bit_length=128))
    nonce = os.urandom(12)
    assert aes.decrypt(nonce, aes.encrypt(nonce, b'example', None), None) == b'example'
if mode == 'torch':
    import torch
    torch.set_num_threads(1)
    assert torch.version.cuda is None
    assert (torch.tensor([[2,3]]) @ torch.tensor([[4],[5]])).item() == 23
print('PASS', mode)
