"""Teach only this interpreter's bundled pip about SynapseOS glibc wheels."""
import base64
import csv
import hashlib
import io
from pathlib import Path
import sys
import zipfile

wheel = Path(sys.argv[1])
if hashlib.sha256(wheel.read_bytes()).hexdigest() != sys.argv[2]:
    raise ValueError("unexpected upstream pip wheel")
tags = "pip/_vendor/packaging/tags.py"
needle = b'    elif platform.system() == "Linux":\n'
branch = b'''    elif (platform.system() == "SynapseOS" and sys.platform == "linux"
          and platform.machine() == "x86_64" and not _32_BIT_INTERPRETER):
        # Keep native platform tags first. Let packaging check ELF and libc.
        def synapse_platforms():
            yield from _generic_platforms()
            yield from _manylinux.platform_tags(["x86_64"])
        return synapse_platforms()
'''
tmp = wheel.with_suffix(".tmp")
with zipfile.ZipFile(wheel) as src, zipfile.ZipFile(tmp, "x") as dst:
    record, = (n for n in src.namelist() if n.endswith(".dist-info/RECORD"))
    if any(n.endswith(("RECORD.jws", "RECORD.p7s")) for n in src.namelist()):
        raise ValueError("signed pip wheel requires review")
    code = src.read(tags)
    if code.count(needle) != 1 or b'import sys\n' not in code:
        raise ValueError("review packaging.tags platform dispatch")
    code = code.replace(needle, branch + needle)
    compile(code, tags, "exec")
    rows = list(csv.reader(io.StringIO(src.read(record).decode())))
    row, = (r for r in rows if r[0] == tags)
    digest = base64.urlsafe_b64encode(hashlib.sha256(code).digest()).rstrip(b"=").decode()
    row[1:] = ["sha256=" + digest, str(len(code))]
    output = io.StringIO(newline="")
    csv.writer(output, lineterminator="\n").writerows(rows)
    changes = {tags: code, record: output.getvalue().encode()}
    for info in src.infolist():
        data = changes[info.filename] if info.filename in changes else src.read(info)
        dst.writestr(info, data)
tmp.replace(wheel)
