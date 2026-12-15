"""Summarize one count-only experiment 56 log per fixture. Print JSON; see bench/probes/."""
import argparse
import json
import math
import sys
from pathlib import Path


def summarize(path):
    total = eligible = failed = losers = probe_ns = loser_ns = 0
    bounds = {key: {'hits': 0, 'false_rejections': 0, 'above_reference_score': 0, 'gross_ns': 0}
              for key in ('witness', 'full_hull')}
    with path.open(encoding='utf-8') as stream:
        for number, line in enumerate(stream, 1):
            fields = line.rstrip('\r\n').split('\t')
            total += 1
            if fields == ['no_incumbent']:
                continue
            if fields in (['clip_failed', '0'], ['clip_failed', '1']):
                failed += 1
                continue
            if len(fields) != 8 or fields[0] != 'bound' or fields[-1] not in ('0', '1'):
                raise ValueError(f'{path}:{number}: unexpected probe row')
            best, witness, full, score = map(float, fields[1:5])
            paid, overhead = map(int, fields[5:7])
            if not all(map(math.isfinite, (best, witness, full, score))) or min(paid, overhead) < 0:
                raise ValueError(f'{path}:{number}: invalid score or duration')
            eligible += 1
            probe_ns += overhead
            if score >= best:
                losers += 1
                loser_ns += paid
            for key, prediction in [('witness', witness), ('full_hull', full)]:
                group = bounds[key]
                group['above_reference_score'] += prediction > score
                if prediction >= best:
                    group['hits'] += 1
                    group['false_rejections'] += score < best
                    group['gross_ns'] += paid
    if not total:
        raise ValueError(f'{path}: empty probe log')
    return dict(file=path.name, proposals=total, clip_failed=failed, compared=eligible,
                non_improving=losers, non_improving_ns=loser_ns, witness_ns=probe_ns, bounds=bounds)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('logs', type=Path, nargs='+', help='one cold solve per log; verify its case grade separately')
    try:
        print(json.dumps([summarize(path) for path in parser.parse_args().logs], indent=2))
    except (OSError, ValueError) as error:
        sys.exit(str(error))
