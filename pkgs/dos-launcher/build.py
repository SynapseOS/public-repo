#!/usr/bin/env python3
# build.py: Сборка лаунчера DOS с готовыми библиотеками Qt
# Автор: Елчинян Арен Артурович, 2026, архитектура AMD64 и ARM64, ABI Qt6 и musl
# Подсистема: графические пакеты, первое изменение: 03.12.2026, последнее изменение: 21.12.2026, доступ: общедоступный
from pathlib import Path
import argparse
import fcntl
import os
import shutil
import subprocess


# Использовать существующий SDK без загрузки и пересборки Qt
def main():
    port = Path(__file__).resolve().parent
    root = port.parents[1]
    parser = argparse.ArgumentParser()
    parser.add_argument('--arch', choices=('amd64', 'arm64'), default='amd64')
    parser.add_argument('--out', type=Path)
    parser.add_argument('--work', type=Path, help='Каталог временной сборки')
    args = parser.parse_args()
    if args.work:
        work = args.work.resolve()
    elif os.environ.get('BUILD_ROOT'):
        work = Path(os.environ['BUILD_ROOT']).resolve() / 'dos-launcher'
    else:
        work = root.parent / 'work/dos' / args.arch / 'launcher'
    work.mkdir(parents=True, exist_ok=True)
    with (work / 'build.lock').open('a') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        build_package(port, root, args, work)


# Собрать файлы и манифест, удерживая блокировку для сборщика образа
def build_package(port, root, args, work):
    payload = work / 'payload'
    target = payload / 'usr/libexec/qt6/dos-launcher'
    target.parent.mkdir(parents=True, exist_ok=True)
    if shutil.disk_usage(work).free < 22 * 1024**3:
        raise RuntimeError('Недостаточно свободного места с резервом 20 ГиБ')
    env = os.environ.copy()
    (work / 'tmp').mkdir(exist_ok=True)
    sdk = Path(env.get('SDK', root / '.sdk')).resolve()
    builds = Path(env.get('BUILD_ROOT', root / 'pkgs/.work')).resolve()
    env.update(SDK=str(sdk), BUILD_ROOT=str(builds), TMPDIR=str(work / 'tmp'))
    probe = builds / 'qt6-base/stage'
    cxx = ['bash', str(root / 'build/cxx-shared.sh')]
    if args.arch == 'arm64':
        if not env.get('SYNDOS_ARM64_QT_SYSROOT'):
            raise RuntimeError('Нужен существующий ARM64 Qt sysroot в SYNDOS_ARM64_QT_SYSROOT')
        probe = Path(env['SYNDOS_ARM64_QT_SYSROOT'])
        candidates = list((probe / 'usr/lib/gcc').glob('aarch64-*/**/crtbeginS.o'))
        if not candidates:
            raise RuntimeError('В ARM64 Qt sysroot отсутствует C++ runtime')
        cxx = ['clang++', '--target=aarch64-alpine-linux-musl', f'--sysroot={probe}',
               f'--gcc-install-dir={candidates[0].parent}', '-fuse-ld=lld', '-fPIC', '-pie']
    if not (probe / 'usr/include/qt6/QtWidgets/QApplication').is_file():
        raise RuntimeError('Нужен подготовленный Qt6 sysroot')
    command = cxx + ['-std=c++20', '-O2', '-Wall', '-Wextra', '-Werror']
    for name in ('', '/QtWidgets', '/QtGui', '/QtCore'):
        command += ['-I', str(probe / ('usr/include/qt6' + name))]
    links = [probe / 'usr/lib', builds / 'qt6-base/payload/usr/lib/qt6/runtime',
             builds / 'qt6-llvm-runtime/payload/usr/lib/qt6/llvm',
             builds / 'weston/payload/usr/lib/weston/runtime']
    command += [str(port / 'main.cpp'), str(port / 'terminal.cpp'), '-L', str(probe / 'usr/lib'),
                '-Wl,-rpath-link,' + ':'.join(map(str, links)), '-Wl,--no-allow-shlib-undefined',
                '-lQt6Widgets', '-lQt6Gui', '-lQt6Core', '-lQt6DBus', '-o', str(target)]
    subprocess.run(command, env=env, check=True)
    compiler = sdk / 'apps/apps/common/musl-cc'
    if args.arch == 'arm64':
        compiler = Path(env.get('SYNDOS_ARM64_CC', root / '.sdk-aarch64/apps/apps/common/musl-cc'))
    launcher = payload / 'bin/dos-launcher'
    launcher.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run([str(compiler), '-O2', '-Wall', '-Wextra', '-Werror',
        '-DAPPLICATION_PATH="/usr/libexec/qt6/dos-launcher"',
        str(root / 'pkgs/qt6-base/launch.c'), '-o', str(launcher)], env=env, check=True)
    desktop = payload / 'usr/share/applications/dos-launcher.desktop'
    desktop.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(port / 'dos-launcher.desktop', desktop)
    # Штатный публичный сборщик добавляет лицензию musl и проверяет содержимое пакета
    env.update(ROOT=str(root), OUT=str(args.out.resolve() if args.out else work / 'packages'),
        TARGET_ARCH='aarch64' if args.arch == 'arm64' else 'x86_64',
        DOS_BUILD_WORK=str(work), DOS_BUILD_PAYLOAD=str(payload))
    subprocess.run(['bash', '-c', '\n'.join([
        'source "$ROOT/build/common.sh"',
        'name=dos-launcher',
        'work="$DOS_BUILD_WORK"',
        'payload="$DOS_BUILD_PAYLOAD"',
        'port="$ROOT/pkgs/dos-launcher"',
        'pack',
    ])], env=env, check=True)


if __name__ == '__main__':
    main()
