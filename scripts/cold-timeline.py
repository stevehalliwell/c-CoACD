"""Stage a serial trace build or render its stderr traces as a cold-solve SVG. See bench/README.md."""
import argparse
import shutil
import sys
from collections import Counter
from html import escape
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PHASES = {'prepare': '#7570a8', 'partition': '#286188', 'merge': '#a45624', 'simplify': '#674065', 'output': '#5b6770'}
WORK = {'hausdorff': '#08776e', 'hull': '#5f77bd', 'triangulate': '#d68628', 'filter': '#9c527f', 'clip': '#70a8c4', 'other': '#d2d6da'}
# Exact anchors: fail closed when source changes. Edits affect only the staged copy.
HOOKS = {
    'public/coacd.cpp': [
        ('CutCache *cuts, std::vector<Mesh> &result) {', 'cold_trace::Run trace;'),
        ('Compute(std::move(m), params, cuts, parts);', 'cold_trace::mark(\'P\', "output");'),
    ],
    'src/process.cpp': [
        ('        parts.clear();', 'cold_trace::mark(\'P\', "partition");'),
        ('logger::info(" - Merge Convex Hulls");', 'cold_trace::mark(\'P\', "merge");'),
        ('logger::info(" - Simplify Convex Hulls");', 'cold_trace::mark(\'P\', "simplify");'),
    ],
    'src/clip.cpp': [
        ('Plane &plane, ClipScratch &scratch)\n    {', 'cold_trace::Work trace("clip");'),
        ('double R[3][3];', 'cold_trace::Work trace("triangulate");'),
        ('int oriN, std::pmr::vector<int> &vertex_map, std::pmr::vector<vec3d> &final_border,\n                                       std::pmr::vector<vec3i> &final_triangles, ClipArena &arena)\n    {', 'cold_trace::Work trace("filter");'),
    ],
    'src/deps_score.cpp': [
        ('deps_min_point_distance(deps_rows a, deps_rows b, double *distance)\n{', 'cold_trace::Work trace("hausdorff");'),
        ('deps_score_workspace *workspace, double *distance)\n{', 'cold_trace::Work trace("hausdorff");'),
    ],
    'src/model_obj.cpp': [('void Model::ComputeCH(Model &convex, QuickHullWorkspace &workspace)\n    {', 'cold_trace::Work trace("hull");')],
}


def stage(dest):
    trees = ('src', 'public', 'bench', '3rd')
    if any(dest.resolve().is_relative_to(ROOT / name) for name in trees):
        raise ValueError('stage outside source directories')
    dest.mkdir(parents=True, exist_ok=False)
    for name in trees:
        shutil.copytree(ROOT / name, dest / name, ignore=shutil.ignore_patterns('.git'))
    for filename in ('build.zig', 'build.zig.zon'):
        shutil.copyfile(ROOT / filename, dest / filename)
    for name, hooks in HOOKS.items():
        path = dest / name
        text = path.read_text(encoding='utf-8')
        for anchor, code in hooks:
            if text.count(anchor) != 1:
                raise ValueError(f'{name}: trace anchor changed: {anchor}')
            text = text.replace(anchor, anchor + '\n    ' + code)
        path.write_text('#include "../bench/cold_timeline.h"\n' + text, encoding='utf-8')


def intervals(path):
    phase, work, last = 'prepare', 'other', 0
    spans = []
    with path.open(encoding='utf-8') as stream:
        if stream.readline().strip() != 'cold-trace\t1':
            raise ValueError(f'{path}: expected one cold trace')
        for line in stream:
            time, lane, name = line.strip().split('\t')
            time = int(time)
            if time < last:
                raise ValueError('timestamps run backwards')
            if time > last:
                spans.append((last, time, phase, work))
            last = time
            if lane == 'P' and name in PHASES: phase = name
            elif lane == 'W' and name in WORK: work = name
            elif lane == 'E' and name == 'end' and last > 0 and stream.read().strip() == 'complete': return spans
            else: raise ValueError(f'{path}: invalid or incomplete trace')
    raise ValueError(f'{path}: missing trace end')


def render(files, bins=80):
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1040 {168+198*len(files)}" role="img" aria-labelledby="title desc">',
           '<title id="title">Cold decomposition timeline</title><desc id="desc">Phase bands show elapsed time. Columns show the exclusive work mix in consecutive equal time windows within each run.</desc>',
           '<style>text{font:15px sans-serif;fill:#18272f}.title{font:bold 25px sans-serif}.name{font:bold 18px sans-serif}.small{font-size:13px}</style>',
           '<rect width="100%" height="100%" fill="#fcfcfa"/>']
    def text(x, y, s, cls='small'):
        svg.append(f'<text x="{x}" y="{y}" class="{cls}">{escape(s)}</text>')
    def rect(x, y, w, h, color):
        svg.append(f'<rect x="{x:.3f}" y="{y:.3f}" width="{w:.3f}" height="{h:.3f}" fill="{color}"/>')
    text(24, 36, 'Cold decomposition timeline', 'title')
    text(24, 62, 'Serial native trace • C++ cold solve, not file IO or benchmark qualification • each fixture has its own seconds axis')
    for row, (label, colors) in enumerate([('Phase', PHASES), ('Work', WORK)]):
        y = 90+row*23
        text(24, y, label)
        for j, (key, color) in enumerate(colors.items()):
            x = 110+144*j
            rect(x, y-11, 12, 12, color); text(x+18, y, key)
    for i, (label, path) in enumerate(files):
        spans = intervals(Path(path)); end = spans[-1][1]
        y = 152+198*i; x0, width = 110, 896
        text(24, y, f'{label}  ·  {end/1e9:.3f} s', 'name')
        counts = [Counter() for _ in range(bins)]; phase_totals = Counter(); phases = []
        for a, b, phase, work in spans:
            phase_totals[phase] += b-a
            if not phases or phases[-1][1] != phase: phases.append((a, phase))
            # Split at exact integer bin boundaries; each ns belongs to one bin.
            while a < b:
                k = a*bins//end
                stop = min(b, ((k+1)*end+bins-1)//bins)
                counts[k][work] += stop-a; a = stop
        for (a, phase), (b, _) in zip(phases, phases[1:]+[(end, None)]):
            rect(x0+width*a/end, y+12, width*(b-a)/end, 18, PHASES[phase])
        text(24, y+26, 'Phase'); text(24, y+67, 'Work mix')
        for k, count in enumerate(counts):
            yy = y+36
            for work, color in WORK.items():
                if count[work]:
                    h = 56*count[work]/sum(count.values())
                    rect(x0+width*k/bins, yy, width/bins, h, color); yy += h
        for j in range(5):
            text(x0+width*j/4-6, y+112, f'{end*j/4e9:.2f}s')
        summary = '   ·   '.join(f'{p} <0.1 ms' if t < 100000 else f'{p} {t/1e6:,.1f} ms' for p,t in phase_totals.items())
        text(x0, y+138, summary)
    text(24, 156+198*len(files), f'Each work column = 1/{bins} of that run. Height = share of elapsed time; other = uninstrumented work. Diagnostic only.')
    return '\n'.join(svg+['</svg>'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='action', required=True)
    s = commands.add_parser('stage', help='create an isolated instrumented source tree'); s.add_argument('new_directory', type=Path)
    r = commands.add_parser('render', help='write one SVG to stdout'); r.add_argument('--run', nargs=2, action='append', metavar=('LABEL', 'TRACE'), required=True)
    args = parser.parse_args()
    if args.action == 'stage': stage(args.new_directory)
    else: sys.stdout.buffer.write((render(args.run)+'\n').encode('utf-8'))


if __name__ == '__main__':
    try: main()
    except (OSError, ValueError) as error: sys.exit(str(error))
