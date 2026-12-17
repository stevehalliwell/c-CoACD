#!/usr/bin/env python3
"""Build a separate GCC/gcov cold benchmark. Run from anywhere; mesh paths are cwd-relative."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import gzip
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
CDT = Path('src/cdt')


def group(path):
    name = path.as_posix()
    for prefix, label in [('src/quickhull/', 'QuickHull'),
                          (CDT.as_posix() + '/', 'CDT'), ('public/', 'Public API')]:
        if name.startswith(prefix):
            return label
    return {'src/deps_local_hull.c': 'Local hull', 'src/deps_local_hull.cpp': 'Local hull',
            'src/score_kd3.c': 'KD3', 'src/score_kd3.h': 'KD3',
            'src/sobol_2d.h': 'Sobol 2D', 'src/deps_sobol.cpp': 'Sobol 2D'}.get(name, 'Solver')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', required=True, type=Path, help='new directory for objects, counts and reports')
    parser.add_argument('--hash-object', required=True, type=Path, help='bench/hash.zig object for the GCC target')
    parser.add_argument('--mesh', nargs=2, action='append', default=[], metavar=('ID', 'OBJ'),
                        help='also solve this fixture; cube, L-prism and torus always run')
    parser.add_argument('--jobs', type=int, default=2, help='parallel compilation jobs (default: 2)')
    args = parser.parse_args()
    if args.jobs < 1 or not args.hash_object.is_file():
        parser.error('expected positive --jobs and an existing --hash-object')
    meshes = []
    for name, filename in args.mesh:
        path = Path(filename).resolve()
        if not path.is_file():
            parser.error(f'mesh not found: {path}')
        meshes.extend(['--mesh', name, str(path)])
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)  # never mix counters from prior runs
    build = (ROOT / 'build.zig').read_text(encoding='utf-8')
    sources = []
    for key in ('core_sources', 'public_sources', 'cdt_sources', 'core_c_sources'):
        block = re.search(r'const ' + key + r'\b[^;]+;', build)
        if not block or not (paths := re.findall(r'"([^"]+\.(?:c|cpp))"', block[0])):
            raise ValueError(f'cannot read {key} in build.zig')
        sources.extend(paths)
    flags = ['-O1', '-DNDEBUG', '-DCOACD_STATIC=1', '-I' + str(ROOT / 'public'), '-I' + str(ROOT / 'src')]

    def compile_one(source):
        driver = ['gcc', '-std=c99'] if source.endswith('.c') else ['g++', '-std=c++20']
        obj = out / (source.replace('/', '_') + '.o')
        extra = (['-DCOACD_GCOV_COLD', '-DBENCH_ZIG="gcc-gcov"', '-DBENCH_OPTIMIZE="coverage"', '-DBENCH_CPU="host"']
                 if source.startswith('bench/') else ['--coverage'])
        subprocess.run([*driver, *flags, *extra, '-c', ROOT / source, '-o', obj], check=True)
        return obj

    with ThreadPoolExecutor(args.jobs) as pool:
        objects = list(pool.map(compile_one, sources + ['bench/mesh_bench.cpp', 'bench/quality.cpp']))
    exe = out / 'cold-coverage'
    subprocess.run(['g++', '--coverage', *objects, args.hash_object.resolve(), '-o', exe], check=True)
    with (out / 'cases.tsv').open('w', encoding='utf-8') as log:
        subprocess.run([exe, '--cold-only', '--repeat', '1', *meshes], stdout=log, check=True)

    # Union (file, line), not per-TU counts: headers and templates occur more than once.
    mapped = {}
    calls = dict.fromkeys(('coacd::PrepareMesh(', 'coacd::RunDecomposition('), 0)
    for obj in objects[:len(sources)]:
        subprocess.run(['gcov', '--json-format', obj.with_suffix('.gcno').name], cwd=out,
                       stdout=subprocess.DEVNULL, check=True)
        with gzip.open(obj.with_suffix('.gcov.json.gz'), 'rt', encoding='utf-8') as stream:
            data = json.load(stream)
        # An empty TU (e.g. disabled logger) has a notes file but no counters.
        if data['files'] and not obj.with_suffix('.gcda').is_file():
            raise ValueError(f'no profile for {obj.name}')
        for record in data['files']:
            path = (Path(data['current_working_directory']) / record['file']).resolve()
            if not path.is_relative_to(ROOT):
                continue
            if path == ROOT / 'public/coacd.cpp':
                for function in record['functions']:
                    for prefix in calls:
                        if function['demangled_name'].startswith(prefix):
                            calls[prefix] += function['execution_count']
            lines = mapped.setdefault(path, {})
            for line in record['lines']:
                n = line['line_number']
                lines[n] = lines.get(n, False) or line['count'] > 0

    if calls['coacd::PrepareMesh('] != 0 or calls['coacd::RunDecomposition('] != 3 + len(args.mesh):
        raise ValueError(f'cold-solve profile window mismatch: {calls}')

    totals, details = {}, {}
    for directory in ('src', 'public'):
        for path in sorted((ROOT / directory).rglob('*')):
            if path.suffix not in ('.h', '.hpp', '.c', '.cpp'):
                continue
            rel = path.relative_to(ROOT)
            lines = mapped.get(path, {})
            size = len(path.read_bytes().splitlines())
            if any(not 1 <= n <= size for n in lines):
                raise ValueError(f'invalid gcov source locations: {rel}')
            counts = dict(physical=size, mapped=len(lines), hit=sum(lines.values()))
            row = totals.setdefault(group(rel), dict.fromkeys(counts, 0))
            for key, count in counts.items():
                row[key] += count
            details[rel.as_posix()] = dict(
                **counts, hit_lines=sorted(n for n in lines if lines[n]),
                unhit_mapped_lines=sorted(n for n in lines if not lines[n]))
    if not all(row['hit'] for row in totals.values()):
        raise ValueError('missing coverage for an expected component; inspect gcov source paths')
    (out / 'lines.json').write_text(json.dumps(details, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(totals, indent=2))


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f'coverage failed: {error}')
