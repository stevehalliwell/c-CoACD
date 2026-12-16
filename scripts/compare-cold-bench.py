#!/usr/bin/env python3
"""Compare two Windows coacd-bench builds in fresh, interleaved cold processes.

Manifest matches run-bench-corpus.mjs (id, obj, sha256, optional probes).
Optional hullSha256 pins the expected ordered solver output. Each block is
ABBA or BAAB. Use counted builds only with --allocation-diagnostic.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import statistics
import subprocess
import sys


ID = re.compile(r'[A-Za-z0-9][A-Za-z0-9_-]{0,79}')
SHA = re.compile(r'[a-f0-9]{64}')


def require(condition, message):
    if not condition:
        raise ValueError(message)


def entry_text(value, pattern):
    return isinstance(value, str) and pattern.fullmatch(value) is not None


def workload(recipe):
    cases = json.loads(recipe.read_text(encoding='utf-8'))['cases']
    require(isinstance(cases, list) and 0 < len(cases) <= 64, 'expected 1..64 cases')
    ids = set()
    for case in cases:
        name = case['id']
        require(entry_text(name, ID) and name.lower() not in ids, 'invalid or duplicate case ID')
        ids.add(name.lower())
        mesh = (recipe.parent / case['obj']).resolve()
        require(entry_text(case['sha256'], SHA), f'invalid OBJ hash for {name}')
        with mesh.open('rb') as stream:
            require(hashlib.file_digest(stream, 'sha256').hexdigest() == case['sha256'], f'OBJ hash differs for {name}')
        frozen = case.get('hullSha256')
        require(frozen is None or entry_text(frozen, SHA), f'invalid frozen hull hash for {name}')
        probes = case.get('probes', [])
        require(isinstance(probes, list) and len(probes) <= 64 and all(
            isinstance(p, list) and len(p) == 8 and entry_text(p[0], ID) and p[1] in ('clear', 'blocked') and
            all(type(x) in (int, float) and math.isfinite(x) for x in p[2:]) for p in probes), f'invalid probes for {name}')
        require(len({p[0] for p in probes}) == len(probes), f'duplicate probe for {name}')
        yield name, mesh, probes, frozen


def rows(path):
    return [line.split('\t') for line in path.read_text(encoding='utf-8').splitlines()]


def only(report, kind):
    hits = [row for row in report if row[0] == kind]
    require(len(hits) == 1, f'expected exactly one {kind} row')
    return hits[0]


def measures(prefix, diagnostic, sample, counters):
    alloc = [row for row in rows(prefix.with_suffix('.log')) if row[0] == 'ordinary_new']
    require(bool(alloc) == diagnostic, 'allocation counters and requested mode do not match')
    if diagnostic:
        return {'requests': sum(int(r[2]) for r in alloc), 'requested_bytes': sum(int(r[3]) for r in alloc)}
    wall_ms = float(sample[4])
    require(math.isfinite(wall_ms) and wall_ms > 0, 'invalid cold solve wall time')
    return {'cold_wall_ms': wall_ms,
            'process_cpu_ms': counters['process_user_ms'] + counters['process_kernel_ms'],
            'peak_working_set_bytes': counters['process_peak_working_set_bytes'],
            'peak_private_commit_bytes': counters['process_peak_private_commit_bytes']}


def compare(config, cases):
    meter = Path(__file__).with_name('measure-bench-process.py')
    variants = {'pinned': config.baseline.resolve(), 'arena': config.candidate.resolve()}
    expected_build = None
    results = []
    for index, (name, mesh, probes, frozen) in enumerate(cases):
        folder = config.output / f'case-{index+1:02d}'
        folder.mkdir()
        args = ['--cold-only', '--no-controls', '--repeat', '1', '--mesh', name, str(mesh)]
        for p in probes:
            args.extend(['--probe', name, *map(str, p)])
        exact = None
        samples = []
        for block in range(config.blocks):
            first = ('pinned', 'arena') if (index + block) % 2 == 0 else ('arena', 'pinned')
            for slot, backend in enumerate((*first, *first[::-1]), 1):
                prefix = folder / f'{block+1:02d}-{slot}-{backend}'
                with prefix.with_suffix('.json').open('xb') as out:
                    proc = subprocess.run([sys.executable, str(meter), '--timeout', str(config.timeout),
                                           '--out', str(prefix), '--', str(variants[backend]), *args], stdout=out)
                require(proc.returncode == 0, f'benchmark failed: {prefix}.json')
                try:
                    report = rows(prefix.with_suffix('.tsv'))
                    build = only(report, 'build')
                    if expected_build is None:
                        expected_build = build
                    require(build == expected_build, 'matched benchmark build settings required')
                    case = only(report, 'case')
                    require(len(case) == 13 and case[1] == name and entry_text(case[2], SHA) and
                            case[-1] in ('baseline', 'exact'), 'bad case report')
                    require(entry_text(case[3], SHA) and (frozen is None or case[3] == frozen), 'frozen ordered hull mismatch')
                    probe_rows = [r[1:] for r in report if r[0] == 'probe']
                    require(probe_rows == [[name, p[0], p[1], 'pass'] for p in probes], 'collision probe mismatch')
                    if exact is None:
                        exact = case[2:-1]
                    require(case[2:-1] == exact, 'ordered hull or quality report mismatch')
                    sample = only(report, 'sample')
                    require(sample[1:4] == [name, '1', 'cold'], 'expected one fresh cold solve')
                    counters = json.loads(prefix.with_suffix('.json').read_text(encoding='utf-8'))
                    samples.append({'backend': backend, 'block': block+1, 'slot': slot,
                                    **measures(prefix, config.allocation_diagnostic, sample, counters)})
                except (ValueError, KeyError, IndexError) as error:
                    raise ValueError(f'{prefix}.tsv: {error}') from error
        metrics = [key for key in samples[0] if key not in ('backend', 'block', 'slot')]
        medians = {backend: {key: statistics.median(s[key] for s in samples if s['backend'] == backend)
                             for key in metrics} for backend in variants}
        results.append({'id': name, 'exact': True, 'probes': len(probes), 'samples': samples, 'medians': medians})
        print(f'Case {index+1}/{len(cases)} passed exactness', file=sys.stderr, flush=True)
    return {'build': expected_build[1:], 'blocks': config.blocks,
            'mode': 'allocation-diagnostic' if config.allocation_diagnostic else 'clean-cold', 'cases': results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name, help_text in [('baseline', 'pinned benchmark executable'), ('candidate', 'candidate benchmark executable'),
                            ('manifest', 'JSON manifest'), ('output', 'new local output directory')]:
        parser.add_argument(name, type=Path, help=help_text)
    parser.add_argument('--blocks', type=int, default=1, help='1..8 four-process blocks per case (default: 1)')
    parser.add_argument('--timeout', type=int, default=180, help='seconds per process (default: 180)')
    parser.add_argument('--allocation-diagnostic', action='store_true', help='require counted builds; report only allocation metrics')
    config = parser.parse_args()
    if sys.platform != 'win32' or not 1 <= config.blocks <= 8 or not 1 <= config.timeout <= 3600:
        parser.error('requires native Windows Python, 1..8 blocks, and 1..3600 seconds per process')
    try:
        require(config.baseline.is_file() and config.candidate.is_file(), 'benchmark executable not found')
        require(config.baseline.resolve() != config.candidate.resolve(), 'provide distinct benchmark executables')
        cases = list(workload(config.manifest))
        config.output.mkdir()
        result = compare(config, cases)
        with (config.output / 'summary.json').open('x', encoding='utf-8') as stream:
            json.dump(result, stream, indent=2)
            stream.write('\n')
        print(json.dumps({'ok': True, 'cases': len(cases), 'summary': str(config.output / 'summary.json')}))
        return 0
    except (OSError, ValueError, KeyError, IndexError, TypeError, OverflowError) as error:
        print(f'Cold comparison: {error}', file=sys.stderr)
        print(json.dumps({'ok': False, 'code': 'comparison_failed'}))
        return 1


if __name__ == '__main__':
    sys.exit(main())
