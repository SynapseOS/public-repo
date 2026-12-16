"""Проверки исходных данных и результата отдельной сборки Debian amd64."""
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import subprocess
import sys
import tarfile

HERE = Path(__file__).resolve().parent
PREFIX = "usr/lib/python-glibc/"
PROBE = "_synprobe.cpython-313-x86_64-linux-gnu.so"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check_inputs():
    deps = (HERE / "build-deps.txt").read_text().splitlines()
    require(deps and len(set(deps)) == len(deps), "empty or duplicate build dependencies")
    for dep in deps:
        require(re.fullmatch(r"[a-z0-9][a-z0-9+.-]*", dep), dep)
    spec = json.loads((HERE.parents[1] / "pkgs/python/port.json").read_text())
    manifest = json.loads((HERE / "manifest.json").read_text())
    version = manifest["version"].split("-")[0]
    require(version.startswith("3.13.") and spec["source_directory"] == "Python-" + version,
            "update the candidate and its ABI tests together with CPython")
    require(manifest["name"] == "python-glibc" and manifest["arch"] == "x86_64",
            "wrong package")
    require(manifest["depends"] == ["glibc >= 2.44.0-r7", "bash"], "unexpected target dependencies")
    for pin in (spec, spec["pip_bootstrap"]):
        require(re.fullmatch("[0-9a-f]{64}", pin["sha256"]), "missing source or wheel hash")
    for script in ("smoke.py", "verify.py", "pip-platform.py"):
        compile((HERE / script).read_bytes(), script, "exec")
    print("Candidate inputs OK", version, len(deps), "host packages")
    return manifest


def unpack(pkg, destination, expected):
    with pkg.open("rb") as stream:
        require(pkg.stem == hashlib.file_digest(stream, "sha256").hexdigest(), "archive hash")
    with tarfile.open(pkg, "r:") as archive:
        members = archive.getmembers()
        require(members[0].isfile() and members[0].name == "manifest.json", "manifest location")
        m = json.load(archive.extractfile(members[0]))
        for key in ("name", "version", "abi", "arch", "depends", "conflicts", "kind", "format"):
            require(m[key] == expected[key], key)
        require(0 < len(m["files"]) == len(members) - 1 <= 4096, "member count")
        for member, row in zip(members[1:], m["files"], strict=True):
            path = row["path"]
            require(member.isfile() and row["type"] == "file" and member.name == "payload/" + path,
                    "archive member")
            require(str(PurePosixPath(path)) == path and ".." not in path.split("/"), path)
            require(path == "bin/python3-glibc" or path.startswith(
                (PREFIX, "usr/share/licenses/python-glibc/")), path)
            require(row["mode"] == member.mode in (420, 493) and member.size == row["size"], path)
            contents = archive.extractfile(member).read()
            require(hashlib.sha256(contents).hexdigest() == row["sha256"], path)
            target = destination / path
            target.parent.mkdir(parents=True, exist_ok=True)
            with target.open("xb") as out:
                out.write(contents)
            target.chmod(member.mode)
    require(os.access(destination / "bin/python3-glibc", os.X_OK), "launcher missing")
    require((destination / "bin/python3-glibc").read_text().startswith("#!/bin/bash\n"), "launcher shell")
    import zipfile
    with zipfile.ZipFile(destination / PREFIX / "lib/python313.zip") as landmark:
        require(not landmark.namelist(), "unexpected shadow stdlib")
    print("Verified temporary spkg", pkg.name, len(m["files"]), "files")


def run(stage, manifest):
    package, = (stage / "out").glob("*.spkg")
    install = stage / "unpacked"
    unpack(package, install, manifest)
    base = install / PREFIX
    python = base / "bin/python3.13"
    env = {"PATH": "/usr/bin:/bin", "HOME": str(stage), "LC_ALL": "C.UTF-8",
           "LD_LIBRARY_PATH": str(base / "lib"), "PIP_CONFIG_FILE": "/dev/null",
           "PIP_NO_INDEX": "1", "PIP_DISABLE_PIP_VERSION_CHECK": "1"}
    # На Debian пакет распакован под временным префиксом. В госте проверяется штатный RPATH.
    def call(exe, *args):
        subprocess.run([exe, "-IB", *args], env=env, cwd=stage, check=True)

    (stage / "smoke.py").write_bytes((HERE / "smoke.py").read_bytes())
    require((stage / PROBE).is_file(), "missing C extension")
    call(python, "smoke.py", "base", base)
    call(python, "-m", "venv", "--copies", stage / "venv")
    py = stage / "venv/bin/python"
    call(py, "-m", "pip", "--version")
    call(py, "-m", "pip", "check")
    call(py, "smoke.py", "venv", base)


if __name__ == "__main__":
    candidate = check_inputs()
    if sys.argv[1:] != ["--check"]:
        run(Path(sys.argv[1]).resolve(), candidate)
