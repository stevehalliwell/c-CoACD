#!/usr/bin/env python3
"""Index source-level C/C++ calls and type uses; never delete from this report automatically."""
import argparse
from collections import Counter
from functools import lru_cache
import json
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', required=True, type=Path, help='new directory for symbols, sites and DOT')
    parser.add_argument('--system-include', action='append', default=[], help='extra compiler system include directory')
    parser.add_argument('--gcc-graphs', action='store_true', help='also emit GCC -O0 instantiated call graphs (.ci) per TU')
    args = parser.parse_args()
    try:
        from clang.cindex import Index, CursorKind as K, conf
    except ImportError:
        parser.error('install libclang==18.1.1 in a tooling environment')
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    os.chdir(ROOT)
    build = Path('build.zig').read_text(encoding='utf-8')
    sources = []
    for key in ('core_sources', 'public_sources', 'cdt_sources', 'core_c_sources'):
        sources += re.findall(r'"([^"]+\.(?:c|cpp))"', re.search(r'const ' + key + r'\b[^;]+;', build)[0])
    sources += ['main.cpp', 'bench/mesh_bench.cpp', 'bench/quality.cpp']
    sources += sorted(p.as_posix() for p in Path('tests').rglob('*')
                      if p.suffix in ('.cpp', '.c') and not p.is_relative_to('tests/reference/cdt'))
    # Side-mask replay requires modifications to pinned CDT; not a current-tree TU.
    sources += sorted(p.as_posix() for p in Path('bench/probes').glob('*.cpp') if p.name != 'check_triangle_side_masks.cpp')
    functions = {K.FUNCTION_DECL, K.CXX_METHOD, K.FUNCTION_TEMPLATE, K.CONSTRUCTOR, K.DESTRUCTOR, K.CONVERSION_FUNCTION}
    types = {K.CLASS_DECL, K.STRUCT_DECL, K.CLASS_TEMPLATE, K.CLASS_TEMPLATE_PARTIAL_SPECIALIZATION,
             K.ENUM_DECL, K.TYPEDEF_DECL, K.TYPE_ALIAS_DECL, K.UNION_DECL}
    tracked = functions | types
    symbols, sites, unresolved = {}, set(), set()
    index = Index.create()

    @lru_cache(None)
    def local(filename):
        path = Path(filename).resolve()
        return path.relative_to(ROOT).as_posix() if path.is_relative_to(ROOT) else None

    def location(cursor):
        loc = cursor.location
        return (local(loc.file.name), loc.line, loc.column) if loc.file else (None, 0, 0)

    def symbol(cursor):
        # Referring to a concrete template specialization is a use of its source template.
        pattern = conf.lib.clang_getSpecializedCursorTemplate(cursor)
        cursor = pattern or cursor
        path, line, _ = location(cursor)
        usr = cursor.get_usr()
        if not usr or not path:
            return None
        if cursor.spelling == 'main':
            usr += ':' + path
        if usr not in symbols:
            names = [cursor.displayname]
            parent = cursor.semantic_parent
            while parent and parent.kind != K.TRANSLATION_UNIT:
                if parent.spelling:
                    names.append(parent.spelling)
                parent = parent.semantic_parent
            symbols[usr] = dict(name='::'.join(reversed(names)), kind=cursor.kind.name,
                                file=path, line=line)
        if cursor.is_definition():
            symbols[usr]['definition'] = [path, line]
        return usr

    def walk(cursor, owner):
        kind = cursor.kind
        path, line, col = location(cursor)
        if not path:
            return
        if kind in tracked:
            owner = symbol(cursor) or owner
        elif kind in (K.FIELD_DECL, K.VAR_DECL, K.PARM_DECL):
            # Covers auto and an inline class definition followed by a member declarator.
            ref = cursor.type.get_declaration()
            if ref.kind in types and (dest := symbol(ref)):
                sites.add((owner, dest, 'type', path, line, col))
        elif kind in (K.CALL_EXPR, K.TYPE_REF, K.TEMPLATE_REF, K.CXX_BASE_SPECIFIER,
                      K.DECL_REF_EXPR, K.MEMBER_REF_EXPR):
            ref = cursor.referenced
            if ref and ref.kind in tracked:
                dest = symbol(ref)
                if dest:
                    role = 'type' if ref.kind in types else 'call' if kind == K.CALL_EXPR else 'function-ref'
                    sites.add((owner, dest, role, path, line, col))
            elif kind == K.CALL_EXPR:
                unresolved.add((owner, path, line, col, cursor.spelling))
        for child in cursor.get_children():
            walk(child, owner)

    for source in sources:
        flags = ['-std=c99' if source.endswith('.c') else '-std=c++20', '-DWITH_3RD_PARTY_LIBS=0',
                 '-DDISABLE_SPDLOG=1', '-DCOACD_STATIC=1',
                 '-I.', '-Isrc', '-Isrc/cdt', '-Ipublic',
                 '-DBENCH_CPU="index"', '-DBENCH_OPTIMIZE="index"', '-DBENCH_ZIG="index"']
        if args.gcc_graphs:
            directory = out / 'compiled'
            directory.mkdir(exist_ok=True)
            obj = directory / (source.replace('/', '_') + '.o')
            driver = 'gcc' if source.endswith('.c') else 'g++'
            subprocess.run([driver, *flags, '-O0', '-fcallgraph-info', '-c', source, '-o', obj], check=True)
            obj.unlink()  # retain graph, not an unshipped copy of every object
        for include in args.system_include:
            flags += ['-isystem', include]
        unit = index.parse(source, args=flags)
        errors = [str(d) for d in unit.diagnostics if d.severity >= 3]
        if errors:
            raise ValueError(source + ': ' + '\n'.join(errors))
        for child in unit.cursor.get_children():
            walk(child, '@file:' + source)

    # A no-inbound symbol is a review candidate, not proof of unreachability.
    used = {dest for caller, dest, *_ in sites if caller != dest}
    report = dict(units=sources, symbols=dict(sorted(symbols.items())),
                  site_format=['owner_usr', 'target_usr', 'role', 'file', 'line', 'column'],
                  sites=sorted(sites), unresolved_calls=sorted(unresolved), no_inbound=sorted(symbols.keys() - used))
    (out / 'usage.json').write_text(json.dumps(report, indent=1) + '\n', encoding='utf-8')
    with (out / 'type-uses.tsv').open('w', encoding='utf-8') as stream:
        stream.write('type\tused_by\tlocation\n')
        rows = {(symbols[b]['name'], symbols.get(a, {}).get('name', a), f'{p}:{n}:{c}')
                for a, b, role, p, n, c in sites if role == 'type'}
        for row in sorted(rows):
            stream.write('\t'.join(row) + '\n')
    with (out / 'review.tsv').open('w', encoding='utf-8') as stream:
        stream.write('location\tkind\tno_inbound_reference_found_to\n')
        for key in sorted(report['no_inbound'], key=lambda k: (symbols[k]['file'], symbols[k]['line'], k)):
            s = symbols[key]
            stream.write(f"{s['file']}:{s['line']}\t{s['kind']}\t{s['name']}\n")
    edges = sorted({(a, b) for a, b, role, *_ in sites if role == 'call'})
    with (out / 'calls.dot').open('w', encoding='utf-8') as stream:
        stream.write('digraph calls {\n')
        for key in sorted({s for edge in edges for s in edge}):
            stream.write(f'  {json.dumps(key)} [label={json.dumps(symbols.get(key, {}).get("name", key))}];\n')
        for a, b in edges:
            stream.write(f'  {json.dumps(a)} -> {json.dumps(b)};\n')
        stream.write('}\n')
    print(json.dumps(dict(units=len(sources), symbols=len(symbols), direct_call_edges=len(edges),
                          sites=Counter(site[2] for site in sites), unresolved_calls=len(unresolved),
                          no_inbound=len(report['no_inbound']))))


if __name__ == '__main__':
    try:
        main()
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        sys.exit(f'index failed: {error}')
