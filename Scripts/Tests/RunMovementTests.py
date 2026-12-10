#!/usr/bin/env python3
"""Run engine-independent movement tests; no UE or OBS is launched."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import os


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cxx', default=os.environ.get('CXX', 'g++'), help='GCC/Clang-compatible C++17 compiler executable')
    parser.add_argument('--python-only', action='store_true')
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    tests = root / 'Tools' / 'Tests' / 'Movement'
    env = dict(os.environ, PYTHONDONTWRITEBYTECODE='1')
    if not args.python_only:
        compiler = shutil.which(args.cxx)
        if not compiler:
            parser.error('C++ compiler not found; install g++/clang++ or use --python-only')
        with tempfile.TemporaryDirectory(prefix='ai-movement-tests-') as out:
            for source in sorted(tests.glob('test_*.cpp')):
                exe = Path(out) / (source.stem + ('.exe' if os.name == 'nt' else ''))
                print(f'Compile and run {source.name}', flush=True)
                subprocess.run([compiler, '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror', str(source), '-o', str(exe)], cwd=root, check=True)
                subprocess.run([str(exe)], cwd=root, check=True)
    subprocess.run([sys.executable, '-m', 'unittest', 'discover', '-s', str(tests), '-v'], cwd=root, env=env, check=True)
    print('Movement tests passed (engine-independent only).')


if __name__ == '__main__':
    main()
