#!/usr/bin/env python3
"""Small static named-call inventory for this project; no compiler/AST dependency.

It lists function definitions and calls whose names also occur in project source.
Overload resolution, lambdas and Qt signal routing require the manual architecture
review. Run from the project root; --revision additionally needs local Git history.
"""
from pathlib import Path
import argparse
import re
import subprocess


def mask_cpp(text):
    pattern = r'//[^\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\''
    return re.sub(pattern, lambda m: ''.join('\n' if c == '\n' else ' ' for c in m[0]), text)


def inventory(sources):
    records = []
    function = re.compile(r'(?m)^[ \t]*(?:(?:static|inline|explicit|const|virtual)\s+)*(?:[A-Za-z_]\w*(?:::\w+)*(?:<[^;{}]*?>)?[&*]?\s+)+[*&]*([A-Za-z_]\w*(?:::\w+)*)\s*\([^;{}]*\)\s*(?:const\s*)?(?:override\s*)?\{')
    constructor = re.compile(r'(?m)^[ \t]*(?:explicit\s+)?([A-Za-z_]\w*(?:::\w+)*)\s*\([^;{}]*?\)\s*:\s*[^{};]*\{')
    for path, text in sources.items():
        masked = mask_cpp(text)
        seen = set()
        for pattern in [function, constructor]:
            for m in pattern.finditer(masked):
                start = masked.find('{', m.start(), m.end())
                if start in seen:
                    continue
                seen.add(start)
                depth, end = 1, start + 1
                while end < len(masked) and depth:
                    depth += (masked[end] == '{') - (masked[end] == '}')
                    end += 1
                name = m[1]
                calls = set(re.findall(r'\b([A-Za-z_]\w*(?:::\w+)*)\s*\(', masked[start + 1:end - 1]))
                records.append(dict(path=path, name=name, line=text.count('\n', 0, m.start()) + 1, end=text.count('\n', 0, end) + 1, calls=calls))
    names = {r['name'].split('::')[-1] for r in records}
    qualified = {r['name'] for r in records}
    for r in records:
        r['calls'] = sorted(n for n in r['calls'] if n.split('::')[-1] in names and ('::' not in n or n in qualified) and n != r['name'])
    return sorted(records, key=lambda r: (r['path'], r['line']))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--revision')
    parser.add_argument('--output', required=True)
    args = parser.parse_args()
    if args.revision:
        paths = subprocess.check_output(['git', 'ls-tree', '-r', '--name-only', args.revision, 'src'], text=True).splitlines()
        sources = {p: subprocess.check_output(['git', 'show', f'{args.revision}:{p}'], text=True) for p in paths if p.endswith('.cpp')}
    else:
        sources = {str(p): p.read_text() for p in sorted(Path('src').rglob('*.cpp'))}
    records = inventory(sources)
    label = args.revision or 'current working tree'
    lines = [f'# 函数与具名调用索引（{label}）', '',
        f'共 {len(sources)} 个 .cpp、{sum(len(t.splitlines()) for t in sources.values())} 行、{len(records)} 个具名函数/构造函数定义。', '',
        '此表按源码定义和函数体中的具名调用生成，包含 ImagePane 的类内方法；不是编译器调用图。',
        '局部 lambda、Qt 信号分发、重载目标和间接调用由架构审查文档补充。条件编译分支均列出。', '']
    for path, text in sorted(sources.items()):
        lines += [f'## {path}', '', f'{len(text.splitlines())} 行。', '', '| 函数 | 定义行 | 项目内具名调用 |', '| --- | ---: | --- |']
        for r in records:
            if r['path'] == path:
                calls = ', '.join(f'`{n}`' for n in r['calls']) or '—'
                lines.append(f'| `{r["name"]}` | {r["line"]} | {calls} |')
        lines.append('')
    out = Path(args.output)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text('\n'.join(lines).rstrip() + '\n')
    print(f'{out}: {len(records)} named definitions')


if __name__ == '__main__':
    main()
