"""List allocation-related source lines for review, not proven heap calls (TSV to stdout)."""
import argparse
import csv
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TREES = ('src', 'public', '3rd/cdt/CDT/include')
# Preserve line numbers; remove ordinary literals and comments before matching.
NONCODE = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', re.S)
RULES = {
    'new/delete': r'\b(?:new|delete)\b',
    'factory': r'\bmake_(?:shared|unique)(?:_for_overwrite)?\s*<',
    'allocator': r'\b(?:malloc|calloc|realloc|free|aligned_alloc|_aligned_malloc|_aligned_free|memalign|btAligned(?:Alloc|Free)(?:Internal)?|(?:do_)?(?:de)?allocate)\s*(?:<|\()',
    'resource': r'\b(?:monotonic_buffer_resource|memory_resource|new_delete_resource|polymorphic_allocator)\b',
    'container': r'\b(?:vector|deque|list|forward_list|map|set|multimap|multiset|unordered_map|unordered_set|queue|priority_queue|stack|btAlignedObjectArray)\s*<',
    'string/stream': r'\b(?:string|wstring|basic_string|stringstream|ostringstream|istringstream|ifstream|ofstream)\b',
    'container operation': r'(?:\.|->)\s*(?:reserve|resize|rehash|push(?:_back|_front)?|emplace(?:_back|_front)?|try_emplace|insert(?:_or_assign)?|assign|append|shrink_to_fit)\s*\(',
    'boost': r'\bboost::',
}
RULES = {k: re.compile(v) for k,v in RULES.items()}


def rows():
    for root in TREES:
        if not (ROOT/root).is_dir(): raise FileNotFoundError(root)
    files = [ROOT/'main.cpp', *(p for root in TREES for p in sorted((ROOT/root).rglob('*'))
                                if p.suffix in {'.c','.cpp','.cc','.h','.hpp','.inl'})]
    for p in files:
        text = p.read_text(encoding='utf-8')
        code = NONCODE.sub(lambda m: ' ' + '\n'*m.group().count('\n'), text)
        for n,(original,line) in enumerate(zip(text.split('\n'),code.split('\n'),strict=True),1):
            if line.lstrip().startswith('#include'): continue
            tags = [k for k,rx in RULES.items() if rx.search(line)]
            if 'new/delete' in tags and re.search(r'=\s*delete\s*;', line): tags.remove('new/delete')
            if tags: yield p.relative_to(ROOT).as_posix(),n,', '.join(tags),original.strip()


if __name__ == '__main__':
    argparse.ArgumentParser(description=__doc__).parse_args()
    sys.stdout.reconfigure(encoding='utf-8')
    out = csv.writer(sys.stdout, delimiter='\t', lineterminator='\n')
    out.writerow(('path','line','review_tags','source'))
    for row in rows(): out.writerow(row)
