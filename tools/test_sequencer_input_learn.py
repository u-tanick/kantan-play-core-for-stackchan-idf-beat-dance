#!/usr/bin/env python3
"""Run the real Sequencer menu/commander/operator Learn path on Apple Silicon.

Build `pio run -e native_m1mac` first. All test settings are isolated in a
temporary directory; no attached hardware or user's saved songs are touched.
"""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / '.pio/build/native_m1mac'
DEPS = ROOT / '.pio/libdeps/native_m1mac'
includes = [ROOT / 'main', DEPS / 'M5Unified/src', next(DEPS.glob('M5GFX*/src')),
            DEPS / 'ArduinoJson/src', Path('/opt/homebrew/include'), Path('/opt/homebrew/include/SDL2')]
objects = [str(p) for p in (BUILD / 'src').rglob('*.o')
           if p.name not in {'main.o', 'sdl_main.o', 'task_commander.o'}]
assert objects, 'Build native_m1mac first'
libraries = [str(p) for p in BUILD.glob('lib*/*.a')]
with tempfile.TemporaryDirectory(prefix='sequencer-input-learn-') as directory:
    binary = str(Path(directory) / 'check')
    command = ['clang++', '-arch', 'arm64', '-std=c++17', '-DM5GFX_BOARD=board_M5StackCore2',
               '-DM5GFX_SHOW_FRAME', '-DM5GFX_ROTATION=1', '-DM5GFX_SCALE=2']
    command += ['-I' + str(p) for p in includes]
    command += [str(ROOT / 'tools/test_sequencer_input_learn.cpp')] + objects + libraries
    command += ['-L/opt/homebrew/lib', '-lSDL2', '-L' + str(ROOT / 'main/kantan-music/m1mac'),
                '-lkantan-music', '-o', binary]
    subprocess.run(command, check=True)
    result = subprocess.run([binary], cwd=directory, capture_output=True, text=True, timeout=90)
    print('\n'.join(line for line in result.stdout.splitlines() if line.startswith('PASS')))
    if result.returncode:
        print(result.stdout[-3000:])
        print(result.stderr)
    result.check_returncode()
