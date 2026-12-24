#!/usr/bin/env python3
"""Reads Orbiter's performance logs (PerfLog/perf_*.log beside Orbiter.log; OVP/VulkanClient/PerfLog.h).

  perflog.py [FILE or directory] [-a]    a table of the session (the newest log in a directory), then what
                                         rose in its slow stretches against the same view earlier; -a: every line
A line of the table: seconds into the session, fps, median / 99 % / worst frame [ms], GPU and CPU time [ms],
what held the frames up, GPU clock [MHz], power [W], busy share (all programs, ours) [%], video memory
(ours / whole card / moved out of it) [MB], resident memory [MB], the view.
"""
import glob, os, re, statistics as st, sys


def parse(line):
    d = {'view': (re.search(r'view=\[(.*?)\]', line) or [0, ''])[1], 'others': (re.search(r'others=\[(.*?)\]', line) or [0, ''])[1]}
    d['mixed'], d['paused'] = ' mixed' in line, ' paused' in line
    s = re.sub(r'(view|others)=\[.*?\]', '', line)
    parts = s.split(' | ')
    for p in parts:
        for k, v in re.findall(r'(\w+)=(-?[\d.]+(?:e[+-]?\d+)?)(?= |$)', p):
            d.setdefault(k, float(v))
        if p.startswith(('gpu ', 'cpu ')) and 'sclk' not in p:
            d['_' + p[:3]] = {k: float(v) for k, v in re.findall(r'([^,:]+):([\d.]+)', p[4:])}
        if p.startswith('core'):
            d['_core'] = {k.strip(): float(v) for k, v in re.findall(r'([a-z][a-z -]*):([\d.]+)', p[4:])}
        if p.startswith('worst'):
            d['worst'] = p[6:]
    d['bound'] = (re.search(r'bound=(\w+)', s) or [0, '?'])[1]
    return d


def kind(d):  # the view without its exact numbers
    v = re.sub(r'(alt|dist|fov|focus)=\S*( \S+(?= body))?', '', d['view'])
    return v + ' alt%d' % len(re.sub(r'\D', '', '%d' % max(1, d.get('altm', 1))))


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('-')]
    f = args[0] if args else 'PerfLog'
    if os.path.isdir(f):
        logs = sorted(glob.glob(os.path.join(f, 'PerfLog', '*.log')) or glob.glob(os.path.join(f, '*.log')), key=os.path.getmtime)
        if not logs:
            sys.exit('no logs in ' + f)
        f = logs[-1]
    lines = open(f, errors='replace').read().splitlines()
    print(f)
    print(lines[0])
    L = [parse(x) for x in lines if x.startswith('t=')]
    for d in L:
        m = re.search(r'alt=([\d.e+-]+)', d['view'])
        d['altm'] = float(m.group(1)) if m else 0.0
    if not L:
        sys.exit('no lines yet')
    g = lambda d, k: d.get(k, 0.0)
    print('%7s %6s %6s %6s %6s %6s %6s %-7s %5s %4s %7s %17s %6s  %s' % ('t', 'fps', 'med', 'p99', 'max', 'gpu', 'cpu', 'bound', 'sclk', 'W', 'busy', 'vram/card/out', 'rss', 'view'))
    every = 1 if '-a' in sys.argv else max(1, len(L) // 60)
    slow = []
    first = {}
    for i, d in enumerate(L):
        k = kind(d)
        lv = first.setdefault(k, [])
        base = st.median(x['med'] for x in lv) if len(lv) >= 2 else 0
        s = not d['mixed'] and not d['paused'] and d['med'] > 9 and (base and d['med'] > 1.5 * base or d['med'] > 33)
        if s:
            slow.append((d, lv[:]))
        elif not d['mixed'] and len(lv) < 6:
            lv.append(d)
        if i % every == 0 or s:
            print('%7.0f %6.1f %6.1f %6.1f %6.0f %6.1f %6.1f %-7s %5.0f %4.0f %3.0f/%-3.0f %5.0f/%5.0f/%-5.0f %6.0f  %s%s' % (
                d['t'], d['fps'], d['med'], d['p99'], d['max'], g(d, 'gpu'), g(d, 'cpu'), d['bound'], g(d, 'sclk'), g(d, 'watts'), g(d, 'busy'), g(d, 'ours'),
                g(d, 'resident'), g(d, 'card'), g(d, 'evicted'), g(d, 'rss'), d['view'], '  << slow' if s else ''))
    for x in lines:
        if x.startswith('# slow'):
            print(x)
    if not slow:
        print('no slow stretches (1.5 times the same view earlier in the session, or over 33 ms)')
        return
    print('\nin %d slow lines, against the same view before (medians):' % len(slow))
    lv = next((b for _, b in slow if b), None)
    if not lv:
        print('  (the view was slow from its start: nothing to compare with)')
        return
    out = []
    for part in ('_gpu', '_cpu', '_core'):
        keys = {k for d, _ in slow for k in d.get(part, {})}
        for k in keys:
            a = st.median([x.get(part, {}).get(k, 0) for x in lv] or [0])
            b = st.median(x.get(part, {}).get(k, 0) for x, _ in slow)
            if b - a > 0.3:
                out.append((b - a, '  %-5s %-18s %7.2f -> %7.2f ms' % (part[1:], k, a, b)))
    for _, s in sorted(out, reverse=True)[:14]:
        print(s)
    skip = {'t', 'sim', 'at', 'wait', 'max'}
    for k in sorted({k for d, _ in slow for k in d if not k.startswith('_') and isinstance(d[k], float)} - skip):
        a = st.median([x.get(k, 0) for x in lv] or [0])
        b = st.median(x.get(k, 0) for x, _ in slow)
        if abs(b - a) > max(0.3 * abs(a), 1.0):
            print('  %-24s %10g -> %10g' % (k, a, b))
    print('  other programs:', slow[-1][0]['others'])


main()
