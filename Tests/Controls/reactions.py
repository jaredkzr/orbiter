#!/usr/bin/env python3
"""What every stock ship does on every key: recorded before the table of functions takes over, compared after.

  reactions.py record <out.json> [ship ...]    fly the ships and write what each key changes
  reactions.py compare <old.json> <new.json>   the differences; exit code 1 if there are any

reactions-before.json is what they did before the table (Orbiter layout, 2026-12-24).

One orbit, one ship after the other. Each key is pressed twice (most of them toggle), alone and with Ctrl, Alt and
both; the ship is compared as it is saved, with its engine groups, autopilots, RCS mode, control surfaces and HUD.
Then the keys which are read while held. Runs in the playtest session (Utils/Playtest/orbctl.py), offscreen.

It stops by itself after LIMIT seconds (environment; 800); the same command again goes on where it was."""
import json, os, re, signal, sys, time
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, ROOT + '/Utils/Playtest')

SHIPS = ['DeltaGlider', 'DG-S', 'DeltaGliderV', 'ShuttleA', 'ShuttlePB', 'Atlantis', 'nasa_mmu', 'HST', 'Quadcopter', 'DGDef']
EXTRA = {'DeltaGliderV': 'PRPLEVEL 0:0.500 1:1.000\n  SYS PRESET running', 'DGDef': 'TANK main 1.0\n  TANK rcs 1.0', 'HST': '', 'nasa_mmu': ''}
KEYS = [*'ABCDEFGHIJKLMNOPQRSTUVWXYZ', *'1234567890', 'MINUS', 'EQUALS', 'LBRACKET', 'RBRACKET', 'SEMICOLON', 'APOSTROPHE', 'COMMA',
        'PERIOD', 'SLASH', 'BACKSLASH', 'GRAVE', 'BACK', 'RETURN', 'SPACE', 'INSERT', 'DELETE', 'HOME', 'END', 'PRIOR', 'NEXT',
        *('NUMPAD%d' % i for i in range(10)), 'ADD', 'SUBTRACT', 'MULTIPLY', 'DIVIDE', 'DECIMAL']
MODS = ['', 'Ctrl', 'Alt', 'Ctrl+Alt']
# not pressed: the program's own (windows, pause, time, quit), which stop or move the run
SKIP = {'T', 'R', 'M', 'Ctrl+M', 'Ctrl+P', 'Ctrl+S', 'Ctrl+Q', 'Ctrl+I', 'Ctrl+R', 'Ctrl+Alt+R', 'Ctrl+SPACE'}
LAST = ['E', 'Alt+E', 'SPACE', 'J', 'Alt+J']     # leave the ship or drop a part of it: after everything else, once each
HELD = ['NUMPAD%d' % i for i in range(10)] + ['ADD', 'SUBTRACT', 'MULTIPLY', 'DIVIDE', 'DECIMAL', 'COMMA', 'PERIOD', 'INSERT', 'DELETE', *'WASDQEBGK']
VOLATILE = re.compile(r'^(RPOS|RVEL|AROT|VROT|STATUS|POS|HEADING|PRPLEVEL|TANK|ELEMENTS|FUEL|SYS (?!CTRL)|CREW|STORES|CAB|AFCMODE|T0|MET|ROAM|SEAT|DAMAGE|GLIMIT|CALLS|SHELL)\b')
LUA = r'''(function () local v = vessel.get_focusinterface (); local t = {}
 local function a (n, x) if x ~= nil then t[#t+1] = n .. '=' .. (type (x) == 'number' and string.format ('%.2f', x) or tostring (x)) end end
 a ('focus', v:get_name ()); a ('hud', oapi.get_hudmode ()); a ('rcs', v:get_rcsmode ()); a ('surfaces', v:get_adcmode ())
 for i, n in ipairs ({'killrot', 'level', 'prograde', 'retrograde', 'normal', 'antinormal', 'holdalt'}) do a ('nav ' .. n, v:get_navmode (i)) end
 for n, g in pairs ({main=THGROUP.MAIN, retro=THGROUP.RETRO, hover=THGROUP.HOVER}) do a (n, v:get_thrustergrouplevel (g)) end
 for i, g in ipairs ({'PITCHUP','PITCHDOWN','YAWLEFT','YAWRIGHT','BANKLEFT','BANKRIGHT','RIGHT','LEFT','UP','DOWN','FORWARD','BACK'}) do
  a ('rcs ' .. g, v:get_thrustergrouplevel (THGROUP['ATT_' .. g])) end
 a ('brake left', v:get_wheelbrakelevel (1)); a ('brake right', v:get_wheelbrakelevel (2)); a ('trim', v:get_adclevel (AIRCTRL.ELEVATORTRIM))
 for i = 0, 63 do local x = v:get_animation (i); if x >= 0 then a (string.format ('anim %d', i), string.format ('%.4f', x)) end end
 a ('builder', (oapi.builder_state () or {}).on)
 return table.concat (t, '|') end) ()'''.replace('\n', ' ')


def record(out, ships):
    import orbctl as o
    t0, limit = time.time(), float(os.environ.get('LIMIT', 800))
    signal.signal(signal.SIGTERM, lambda *_: sys.exit('stopped'))       # (the finally below ends the game)
    def late(): return time.time() - t0 > limit
    d = o.session_dir('reactions')
    scn = d + '/reactions.scn'
    os.makedirs(d, exist_ok=True)
    body = ''.join(f'Ship-{i}:{c}\n  STATUS Orbiting Earth\n  ELEMENTS 6771000.0 0.00000 51.6 30.0 0.0 {(i * 7) % 360}.0 51982.6685767396\n  AROT 0 0 0\n'
                   f'  {EXTRA.get(c, "PRPLEVEL 0:1.000 1:1.000")}\nEND\n' for i, c in enumerate(ships))
    open(scn, 'w').write(f'BEGIN_ENVIRONMENT\n  System Sol\n  Date MJD 51982.6685767396\nEND_ENVIRONMENT\nBEGIN_FOCUS\n  Ship Ship-0\nEND_FOCUS\nBEGIN_CAMERA\n'
                         f'  TARGET Ship-0\n  MODE Cockpit\n  FOV 50.00\nEND_CAMERA\nBEGIN_SHIPS\n{body}END_SHIPS\n')
    o.cmd_start('reactions', [scn])
    sess = o.load_session('reactions')

    def r(l):
        x = o.request(sess, l)
        if not x.get('ok'): raise RuntimeError(f'{l}: {x.get("error")}')
        return x.get('result')

    def snap(ship):
        s = r('eval ' + LUA)
        r('lua oapi.save_scenario ("reactions", "x")')
        t = open(d + '/Scenarios/reactions.scn').read()
        m = re.search(rf'^{ship}:.*?$(.*?)^END$', t, re.M | re.S)
        lines = [l.strip() for l in (m[1] if m else '').splitlines() if l.strip()]
        st = dict(x.split('=', 1) for x in s.split('|'))
        for l in lines:
            if VOLATILE.match(l): continue
            k = l.split()
            n = 3 if l.startswith('SYS CTRL') else 1
            st['file ' + ' '.join(k[:n])] = ' '.join(k[n:])
        st['ships'] = str(len(re.findall(r'^\S+:\S+\s*$', t, re.M)))
        return {k: v for k, v in st.items() if k not in idle}

    def diff(a, b): return {k: [a.get(k), b.get(k)] for k in sorted(set(a) | set(b)) if a.get(k) != b.get(k)}

    def settle(ship):     # doors run to their ends (ten times as fast)
        a = snap(ship)
        for _ in range(12):
            r('wait 3'); b = snap(ship)
            if a == b: return b
            r('lua oapi.set_tacc (10)'); r('wait 60'); r('lua oapi.set_tacc (1)'); r('wait 2')
            a = snap(ship)
        return a

    def split(k): p = k.split('+'); return p[:-1], p[-1]
    M = {'Ctrl': 'LCONTROL', 'Alt': 'LALT'}
    idle = set()          # what changes by itself: rotors, an engine running down
    result = json.load(open(out)) if os.path.exists(out) else {}
    def save(): json.dump(result, open(out + '~', 'w'), indent=1, sort_keys=True); os.replace(out + '~', out)
    try:
        r('wait 120')
        for i, c in enumerate(ships):
            ship = f'Ship-{i}'     # (not S1, S2: stars have those names, and the focus stays where it is)
            if c in result and 'done' not in result[c]: continue
            r(f'lua oapi.set_focusobject (oapi.get_objhandle ("{ship}"))'); r('wait 30')
            if r('eval select (2, oapi.get_cameramode ())') != 'cockpit': r('lua oapi.set_cameramode ({mode="cockpit"})'); r('wait 20')
            if r('eval vessel.get_focusinterface ():get_name ()') != ship: raise RuntimeError(f'{c}: not the ship flown')
            got = result.setdefault(c, {'pressed': {}, 'held': {}, 'done': []})
            idle.clear(); moving = set(); a = snap(ship)
            for _ in range(3): r('wait 40'); b = snap(ship); moving |= set(diff(a, b)); a = b
            idle |= moving; idle |= set(got.get('by itself', [])); got['by itself'] = sorted(idle); now = settle(ship)
            combos = [(m + '+' if m else '') + k for k in KEYS for m in MODS]
            for k in [x for x in combos if x not in SKIP and x not in LAST] + LAST:
                if k in got['done']: continue
                if late(): return save()
                before = now
                mods, key = split(k)
                call = f'lua oapi.simulatebufferedkey (OAPI_KEY["{key}"]{"".join(", OAPI_KEY." + M[m] for m in mods)})'
                seen = []
                for _ in range(1 if k in LAST else 2):
                    r(call); r('wait 3'); now = snap(ship); x = set(diff(before, now))
                    if x: now = settle(ship); x |= set(diff(before, now))
                    seen.append(sorted(x)); before = now
                if any(seen): got['pressed'][k] = seen; print(c, k, seen, flush=True)
                if r(f'eval vessel.get_focusinterface ():get_name ()') != ship:
                    r(f'lua oapi.set_focusobject (oapi.get_objhandle ("{ship}"))'); r('wait 10'); now = settle(ship)
                got['done'].append(k); save()
            for k in HELD:
                for m in MODS[:3]:
                    kk = (m + '+' if m else '') + k
                    if 'held ' + kk in got['done']: continue
                    if late(): return save()
                    before = settle(ship)
                    call = f'lua oapi.simulateimmediatekey (OAPI_KEY["{k}"]{"".join(", OAPI_KEY." + M[x] for x in ([m] if m else []))})'
                    for _ in range(8): r(call); r('wait 1')
                    r(call); now = r('eval ' + LUA); st = dict(x.split('=', 1) for x in now.split('|'))
                    x = {a: [before.get(a), st[a]] for a in st if a not in idle and before.get(a) != st[a]}
                    if x: got['held'][kk] = sorted(x); print(c, 'held', kk, x, flush=True)
                    r('wait 5'); got['done'].append('held ' + kk); save()
            del got['done']; save(); print(c, 'complete', round(time.time() - t0), 's', flush=True)
    finally:
        try: o.cmd_stop('reactions')
        except SystemExit: pass


def compare(a, b):
    a, b = json.load(open(a)), json.load(open(b)); n = 0
    # (an autopilot at work: which thrusters burn in that moment says nothing)
    def quiet(v): return [[y for y in x if not y.startswith('rcs ')] if any(y.startswith('nav ') for y in x) else x for x in v] if v and isinstance(v[0], list) else v
    for s in sorted(set(a) | set(b)):
        for how in ('pressed', 'held'):
            x, y = a.get(s, {}).get(how, {}), b.get(s, {}).get(how, {})
            for k in sorted(set(x) | set(y)):
                if quiet(x.get(k)) != quiet(y.get(k)): n += 1; print(f'{s}: {how} {k}: {x.get(k)} -> {y.get(k)}')
    print(n, 'differences'); return n


if __name__ == '__main__':
    a = sys.argv[1:]
    if len(a) >= 2 and a[0] == 'record': record(os.path.abspath(a[1]), a[2:] or SHIPS)
    elif len(a) == 3 and a[0] == 'compare': sys.exit(bool(compare(a[1], a[2])))
    else: sys.exit(__doc__)
