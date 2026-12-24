# Night Sky Cycler
# Copyright (C) 2026 NightSkyCycler authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
# version, with the additional permissions in GPL-EXCEPTIONS.md (Modding Exception and GPL-3.0 Linking Exception).
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.
# You should have received a copy of the GNU General Public License along with this program (LICENSE.txt). If not, see
# <https://www.gnu.org/licenses/>.

"""Generate the MCM Helper files for Night Sky Cycler:
  MCM/Config/NightSkyCycler/config.json, MCM/Config/NightSkyCycler/settings.ini,
  Interface/Translations/NightSkyCycler_english.txt (every visible string goes through a $NSC_ key).

Run: tools/pyenv/Scripts/python.exe projects/NightSkyCycler/mcm/gen_config.py [skies_dir ...]
skies_dir defaults to ../data/SKSE/Plugins/NightSkyCycler/Skies. Only families that have skies there (plus "installed"
and "custom") get a checkbox; each gets its own page with a box per sky. Run again whenever skies change.

Session 11 rework (the in-game test of the first version failed), rules learned from the working configs installed
here (FEC, SkyUI_SE, Footprints) and from the screenshots:
- every page "cursorFillMode": "topToBottom"; the right column starts with "position": 1 (left/right alternated before)
- labels through a translation file: Skyrim's string pool is case-insensitive, so "Rotation" / "Galaxies" / "Blue"
  showed as "rotation" / "galaxies" / "blue" (someone else's lower-case copy of the same word won)
- no "menu" control (the menu without sourceType emptied the whole Rotation page and threw _menuParams errors);
  "Always show" is a button that takes the sky shown now
- hiddenToggle needs PropertyValueBool (a toggle), not PropertyValueInt
- only controls the plugin really applies (the rest showed but did nothing); list in docs/MCM-V2-PLAN.md
"""
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
OUT = HERE / 'MCM' / 'Config' / 'NightSkyCycler'
TR_OUT = HERE / 'Interface' / 'Translations' / 'NightSkyCycler_english.txt'
SKY_DIR = HERE.parent / 'data' / 'SKSE' / 'Plugins' / 'NightSkyCycler' / 'Skies'

# family id (= sky.json "pack", INI key bPack_<id>) -> label (DESIGN 7c)
FAMILIES = {
    'milkyway': 'Milky Way', 'nebula': 'Nebula streams', 'calm': 'Calm skies', 'fullcolour': 'Full colour nebulae',
    'galaxies': 'Galaxies', 'natural': 'Natural colours', 'blue': 'Blue skies', 'red': 'Red skies',
    'realistic': 'Realistic', 'aetherial': 'Aetherial', 'dragonfire': 'Dragonfire', 'twinmoons': 'Twin Moons',
    'auroral': 'Auroral Veil', 'void': 'Void (rare)', 'installed': 'Your installed night sky',
    'custom': 'Imported and custom skies',
    'imported': 'Other sky mods (imported)',     # session 15: tools/import_skies.py, every variant of every sky mod
}
ALWAYS = ['installed', 'custom', 'imported']   # always a box, also when the importer's own MCM pages are not installed
OTHERS = {'installed', 'custom', 'imported'}   # skies of other mods: off by default (same list: Settings::IsPackEnabled)
HIDDEN_PACKS = {'test', '', 'stars'}  # stars = the built-in stars-only fallback (session 24)     # test packs never get a box (the kit ini turns old test packs off)
FAMILY_HELP = {
    'installed': 'The night sky of the mod you already use, as one of the choices. Off by default.',
    'custom': 'Skies you or other mods added. Off by default.',
    'imported': 'The skies the optional Sky Importer made from your other sky mods. Off by default.',
}
MODES = ['Random', 'Seasonal', 'In order', 'Always the same', 'By place', 'Pure random']
TRANSITIONS = ['Unseen', 'Immediate', 'Slow transition']
STYLES = ["Sky's own", 'Soft fade']

# ---------------------------------------------------------------- translation keys
TR = {}          # text -> key


def t(s):
    """visible string -> $NSC_ key (same text = same key)"""
    if s is None or s == '':
        return s
    if s not in TR:
        TR[s] = f'$NSC_{len(TR):03d}'
    return TR[s]


defaults = {}   # (section, key) -> value, for settings.ini


def d(section, key, value):
    defaults[(section, key)] = value


def ident(section, key):
    return f'{key}:{section}'


def at(c, pos=None, **kw):
    if pos is not None:
        c['position'] = pos
    c.update(kw)
    return c


def header(s, pos=None): return at({'text': t(s), 'type': 'header'}, pos)
def empty(pos=None): return at({'type': 'empty'}, pos)


def note(s, help=None, pos=None):
    c = {'text': t(s), 'type': 'text'}
    if help:
        c['help'] = t(help)
    return at(c, pos)


def value_text(label, sid, help, pos=None):
    """a text line showing a [Runtime] string the script fills in"""
    return at({'id': sid, 'text': t(label), 'type': 'text', 'help': t(help),
               'valueOptions': {'value': '', 'sourceType': 'ModSettingString'}}, pos)


def button(label, help, func, params=None, sid=None, pos=None):
    a = {'type': 'CallFunction', 'function': func}
    if params:
        a['params'] = params
    c = {'text': t(label), 'type': 'text', 'help': t(help), 'action': a}
    if sid:   # the button shows a state string the script keeps up to date
        c['id'] = sid
        c['valueOptions'] = {'value': '', 'sourceType': 'ModSettingString'}
    else:
        c['valueOptions'] = {'value': t('Click')}
    return at(c, pos)


def toggle(section, key, label, help, default, pos=None):
    d(section, key, int(default))
    return at({'id': ident(section, key), 'text': t(label), 'type': 'toggle', 'help': t(help),
               'valueOptions': {'sourceType': 'ModSettingBool', 'defaultValue': bool(default)}}, pos)


def slider(section, key, label, help, default, lo, hi, step, fmt, pos=None, integer=False):
    d(section, key, default)
    return at({'id': ident(section, key), 'text': t(label), 'type': 'slider', 'help': t(help),
               'valueOptions': {'min': lo, 'max': hi, 'step': step, 'formatString': fmt,
                                'sourceType': 'ModSettingInt' if integer else 'ModSettingFloat', 'defaultValue': default}}, pos)


def enum(section, key, label, help, default, options, pos=None):
    d(section, key, default)
    return at({'id': ident(section, key), 'text': t(label), 'type': 'enum', 'help': t(help),
               'valueOptions': {'options': [t(o) for o in options], 'sourceType': 'ModSettingInt', 'defaultValue': default}}, pos)


def hotkey(key, label, help):
    """a line showing the key; a click makes the plugin record the next key press (SkyUI's keymap prompt fails in VR)"""
    d('Debug', key, 0)
    return button(label, help + ' Click the line, then press a key on the keyboard, mouse or gamepad within 15 seconds. '
                  'Click it twice for no key.', 'On' + key[1:], sid=f's{key[1:]}:Runtime')


# group conditions: a hiddenToggle (PropertyValueBool on the config script) drives each group
G_FIXED, G_POS, G_NOTFIXED, G_ANIM, G_VIS, G_TWINKLE, G_SEC, G_MIN, G_NIGHT = 1, 2, 3, 4, 5, 6, 7, 8, 9
DRIVERS = {G_FIXED: 'pGrpFixed', G_POS: 'pGrpPositional', G_NOTFIXED: 'pGrpNotFixed', G_ANIM: 'pGrpAnimOn',
           G_VIS: 'pGrpVisibleTrans', G_TWINKLE: 'pGrpTwinkleOn',
           # "Change the sky every": one slider per unit, shown for the chosen unit (and not in "Always the same")
           G_SEC: 'pGrpEverySec', G_MIN: 'pGrpEveryMin', G_NIGHT: 'pGrpEveryNight'}
UNITS = ['Seconds', 'Minutes', 'Nights']


def drivers(*groups):
    return [{'type': 'hiddenToggle', 'groupControl': g,
             'valueOptions': {'sourceType': 'PropertyValueBool', 'propertyName': DRIVERS[g]}} for g in groups]


def only_if(group, c):
    c['groupCondition'] = group
    c['groupBehavior'] = 'hide'
    return c


def page(name, content):
    return {'pageDisplayName': t(name), 'cursorFillMode': 'topToBottom', 'content': content}


def load_skies(sky_dirs):
    skies = {}
    for sky_dir in sky_dirs:
        for f in sorted(Path(sky_dir).rglob('*.json')) if Path(sky_dir).is_dir() else []:
            raw = re.sub(r'^\s*//.*$', '', f.read_text(encoding='utf-8'), flags=re.M)
            try:
                j = json.loads(raw)
            except ValueError:
                print('skip (bad json):', f)
                continue
            for s in (j if isinstance(j, list) else [j]):
                if 'id' not in s or s.get('pack', '').lower() in HIDDEN_PACKS:
                    continue
                skies.setdefault(s['pack'].lower(), []).append((s['id'].lower(), s.get('name', s['id'])))
    return skies


def build(skies):
    fam_ids = [p for p in FAMILIES if p in skies] + [p for p in skies if p not in FAMILIES]
    fam_ids += [p for p in ALWAYS if p not in fam_ids]
    label = lambda p: FAMILIES.get(p, p.replace('_', ' ').title())
    pages = []

    # 1 Tonight
    pages.append(page('Tonight', [
        header("Tonight's sky"),
        value_text('', 'sTonight:Runtime', 'The sky shown now. After Next / Previous the new sky arrives when you close the menu (the menu pauses the sky).'),
        value_text('Family', 'sFamily:Runtime', 'The family of the sky shown now.'),
        empty(),
        button('Show previous sky', 'Go back to the sky before this one.', 'OnPreviousSky'),
        button('Show next sky', 'Switch to the next sky. It arrives with a slow transition when you close the menu.', 'OnNextSky'),
        button('Keep this sky', 'Pause the nightly rotation: the sky stays until you click again. Next / Previous still work. Ends when the game is restarted.', 'OnHoldTonight', sid='sHold:Runtime'),
        header('Hotkeys'),
        hotkey('iKeyPrevious', 'Previous sky', 'Goes back to the sky before.'),
        hotkey('iKeyNext', 'Next sky', 'Switches to the next sky.'),
        hotkey('iKeyPause', 'Pause the timed change', 'Pauses or resumes the change every N seconds / minutes (not the change by nights).'),
        header('Switches', pos=1),
        toggle('General', 'bEnabled', 'Night Sky Cycler enabled', 'Off = the plugin does nothing and your installed night sky is shown unchanged.', True),
        toggle('Debug', 'bNotifySwitch', 'Show the sky name', 'A small "Sky: <name>" message whenever the sky changes. A change made during the day is announced when the stars come out.', False),
        empty(),
        header('Maintenance'),
        button('Reload sky list', 'Re-read the sky definitions and your settings.', 'OnReloadSkies', sid='sReload:Runtime'),
        button('Reset to defaults', 'Set EVERYTHING back to the default: all pages, family and sky boxes, favourites and hotkeys. Click twice: the first click asks, the second one resets.', 'OnResetDefaults', sid='sReset:Runtime'),
        empty(),
        header('About'),
        value_text('Plugin version', 'sVersion:Runtime', 'Version of the Night Sky Cycler plugin.'),
        header('Test tools'),
        toggle('Debug', 'bVerbose', 'Verbose log', 'Write extra lines to NightSkyCycler.log.', False),
    ]))

    # 2 Rotation
    pages.append(page('Rotation', drivers(G_FIXED, G_POS, G_NOTFIXED, G_SEC, G_MIN, G_NIGHT) + [
        header('Order'),
        enum('General', 'iMode', 'Order', 'In order = the list order. Random = every sky once before any repeats. Seasonal = favours skies whose object is best seen in that month of the real sky (the Skyrim months follow ours). Always the same = the sky shown when you choose it. By place = every hold and every other land has its own sky; it changes when you travel, not with time. Pure random = may repeat.', 2, MODES),
        only_if(G_NOTFIXED, enum('General', 'iChangeUnit', 'Change the sky in', 'Seconds or minutes = real time: each sky stays fully visible this long, counted after its transition and only while the night sky is visible (by day, indoors and in menus the timer waits, then goes on where it stopped). Nights = in-game nights; the change happens at midday.', 1, UNITS)),
        only_if(G_SEC, slider('General', 'iEverySeconds', 'Change the sky every', 'Real seconds each sky stays (10 to 60), not counting the transition. For longer, choose Minutes.', 30, 10, 60, 1, '{0} seconds', integer=True)),
        only_if(G_MIN, slider('General', 'iEveryMinutes', 'Change the sky every', 'Real minutes each sky stays (1 to 120).', 3, 1, 120, 1, '{0} minutes', integer=True)),
        only_if(G_NIGHT, slider('General', 'iNightsPerSky', 'Change the sky every', 'In-game nights each sky stays (1 to 30).', 1, 1, 30, 1, '{0} night(s)', integer=True)),
        only_if(G_FIXED, value_text('Always show', 'sFixedName:Runtime', 'The sky shown every night in "Always the same".')),
        button('Always show the current sky', 'Sets the order to "Always the same" with the sky named on the Tonight page. Pick the sky first with Next / Previous on the Tonight page.', 'OnFixCurrent'),
        only_if(G_POS, value_text('This place', 'sPlace:Runtime', 'By place: in Skyrim the nearest hold capital decides, so each of the nine holds has its own sky; Solstheim and other lands have one too. Next / Previous shift all places until you restart. To choose the skies yourself: section [Positions] in SKSE/Plugins/NightSkyCycler.ini.')),
        header('Favourites', pos=1),
        only_if(G_NOTFIXED, slider('Rotation', 'fFavouriteWeight', 'Favourites appear', 'How often a favourite sky comes up compared with the others, in every order. In order and Random: a favourite appears this many times per round, spread out, never twice in a row. 1 = no difference. Tick favourites on the family pages.', 2.0, 1.0, 4.0, 1.0, '{0}x')),
        only_if(G_NOTFIXED, note('Favourites: tick them on the', 'The family pages (Galaxies, Full colour nebulae, ...) have a Favourite box next to every sky.')),
        only_if(G_NOTFIXED, note('family pages (right column).', 'The family pages (Galaxies, Full colour nebulae, ...) have a Favourite box next to every sky.')),
    ]))

    # 3 Skies (families)
    csv = ','.join(fam_ids)
    c = [header('Sky families')]
    for p in fam_ids:
        c.append(toggle('Packs', f'bPack_{p}', label(p), FAMILY_HELP.get(p, f'Allow the {label(p)} skies.'), p not in OTHERS))
    c += [header('All families', pos=1),
          button('Enable all families', 'Tick every family.', 'EnableList', ['Packs', 'bPack_', csv]),
          button('Disable all families', 'Untick every family: the sky then shows our stars only, with no image (the lore-friendly sky).', 'DisableList', ['Packs', 'bPack_', csv]),
          empty(),
          note('A sky plays when its family', 'A sky plays when its family AND its own box (on its family page) are ticked.'),
          note('and its own box are ticked.', 'Every family with skies has its own page in the list on the left.')]
    pages.append(page('Skies', c))

    # per-family sky pages: skies left, favourites right (same rows)
    for p in fam_ids:
        lst = skies.get(p, [])
        for i0 in range(0, len(lst), 40):
            chunk = lst[i0:i0 + 40]
            ids = ','.join(s[0] for s in chunk)
            title = f'{label(p)}' + (f' ({i0 // 40 + 1})' if len(lst) > 40 else '')
            left = [header(f'{label(p)}: allowed')]
            right = [header('Favourite (comes up more often)', pos=1)]
            for sid, name in chunk:
                short = name if len(name) <= 32 else name[:30].rstrip(' -:(') + '...'   # long names ran under the box
                left.append(toggle('Skies', f'bSky_{sid}', short, f'Allow this sky: {name}.', True))
                right.append(toggle('Favourites', f'bFav_{sid}', 'Favourite', f'Make "{name}" come up more often (weight on the Rotation page).', False))
            left += [empty(),
                     button('Enable these skies', 'Tick every sky on this page.', 'EnableList', ['Skies', 'bSky_', ids]),
                     button('Disable these skies', 'Untick every sky on this page.', 'DisableList', ['Skies', 'bSky_', ids])]
            pages.append(page(title, left + right))

    # (session 18) no Animation page: none of the released skies has image animations, the page did nothing.

    # Stars and look
    pages.append(page('Stars and look', drivers(G_TWINKLE) + [
        header('Stars'),
        toggle('Twinkle', 'bEnabled', 'Twinkle', 'Stars shimmer. Off = steady stars.', True),
        only_if(G_TWINKLE, slider('Twinkle', 'fDepth', 'Twinkle strength', 'How far a star dims when it twinkles. 1.00 = as designed; about 1.15 = as strong as in the first versions; 0 = steady.', 1.0, 0.0, 2.0, 0.05, '{2}x')),
        only_if(G_TWINKLE, slider('Twinkle', 'fShare', 'Twinkling stars', 'Share of the stars that twinkle; the rest shine steadily. Which stars is random (in steps of 12.5 %).', 100.0, 0.0, 100.0, 12.5, '{1}%')),
        slider('Stars', 'fBrightness', 'Star brightness', 'Brightness of the stars. 1.00 = as designed; 1.18 = as bright as earlier versions.', 1.0, 0.1, 2.0, 0.05, '{2}x'),
        slider('Stars', 'fDensity', 'Star density', 'Share of the fainter catalogue stars (magnitude 6.5 to 8.5) shown. The stars you can see with the naked eye always stay. Random, in steps of 12.5 %.', 100.0, 0.0, 100.0, 12.5, '{1}%'),
        slider('Stars', 'fFaintDensity', 'Faint star density', 'Share of the 80,000 tiny faint stars shown (magnitude 8.5 to 9.6). Random, in steps of 12.5 %.', 100.0, 0.0, 100.0, 12.5, '{1}%'),
        header('Sky image', pos=1),
        slider('Look', 'fBrightness', 'Image brightness', 'Brightness of the galaxy and nebula image. 1.00 = as designed; lower = fainter. Not for "Your installed night sky", which is shown unchanged.', 1.0, 0.1, 2.0, 0.05, '{2}x'),
        header('Skies of other mods'),
        toggle('Imported', 'bOwnStars', 'Our stars on these skies', 'On = your installed night sky and skies from the Sky Importer keep their galaxy image and get our crisp, twinkling stars. Off = they show the star texture of their own mod. Stars-only imports always show their own stars.', True),
    ]))

    # Transitions
    pages.append(page('Transitions', drivers(G_VIS) + [
        header('Changing the sky'),
        enum('General', 'iTransition', 'When the sky changes', 'Visible = the new sky arrives with a slow transition you can watch (default). Unseen = the sky is swapped only while no stars show (day, interiors, loading); Next and Previous still switch at once. Immediate = at once, for testing.', 2, TRANSITIONS),
        only_if(G_VIS, enum('Transition', 'iStyle', 'Style', "Each sky's own style = wipe, rise, set or split, as the sky defines it. Soft fade = the whole sky fades at once.", 0, STYLES)),
        only_if(G_VIS, slider('Transition', 'fSeconds', 'Duration', 'How long a visible transition takes (5 to 60 seconds).', 20.0, 5.0, 60.0, 1.0, '{0} seconds')),
        header('Notes', pos=1),
        note('A new click during a transition', 'Next or Previous during a transition: going back reverses it smoothly; any other sky waits until the running transition has finished (it speeds up to 3 seconds).'),
        note('reverses or speeds it up.', 'Next or Previous during a transition: going back reverses it smoothly; any other sky waits until the running transition has finished (it speeds up to 3 seconds).'),
    ]))


    for p in fam_ids:   # the script shows these on the Tonight page (the DLL returns the family id)
        d('Families', f'sLabel_{p}', label(p))
    d('General', 'sFixedSky', '')
    for k in ('sTonight', 'sFamily', 'sVersion', 'sHold', 'sFixedName', 'sPlace', 'sReset', 'sReload', 'sKeyNext', 'sKeyPrevious', 'sKeyPause'):
        d('Runtime', k, '')
    return {'modName': 'NightSkyCycler', 'displayName': t('Night Sky Cycler'), 'minMcmVersion': 13,
            'cursorFillMode': 'topToBottom', 'pluginRequirements': ['NightSkyCycler.esp'], 'pages': pages}


def write_ini(path):
    out = ['; MCM Helper defaults for Night Sky Cycler (generated by mcm/gen_config.py). User values: Data\\MCM\\Settings\\NightSkyCycler.ini']
    order = ['General', 'Events', 'Rotation', 'Packs', 'Skies', 'Favourites', 'Look', 'Imported', 'Anim', 'Twinkle', 'Stars', 'Transition',
             'Debug', 'Families', 'Runtime']
    for sec in order:
        items = [(k, v) for (s, k), v in defaults.items() if s == sec]
        if items:
            out.append(f'\n[{sec}]')
            out += [f'{k}={v}' for k, v in items]
    path.write_text('\n'.join(out) + '\n', encoding='utf-8')


def american(s):
    """visible text in American spelling (internal ids/INI keys keep the old spelling: user settings stay valid)"""
    for a, b in (('colour', 'color'), ('Colour', 'Color'), ('favourite', 'favorite'), ('Favourite', 'Favorite'),
                 ('favour', 'favor'), ('Favour', 'Favor'), ('grey', 'gray'), ('Grey', 'Gray')):
        s = s.replace(a, b)
    return s


def write_translations(path):
    """Skyrim interface translation: UTF-16 LE with BOM, "$KEY<TAB>text" lines, CRLF"""
    path.parent.mkdir(parents=True, exist_ok=True)
    lines = [f'{k}\t{american(v)}' for v, k in TR.items()]
    path.write_bytes(b'\xff\xfe' + ('\r\n'.join(lines) + '\r\n').encode('utf-16-le'))


def check(cfg):
    """layout sanity: per page, the right column starts once, left items come before it"""
    problems = []
    for p in cfg['pages']:
        pos = [i for i, c in enumerate(p['content']) if c.get('position') == 1]
        if len(pos) > 1:
            problems.append(f"{p['pageDisplayName']}: {len(pos)} items with position 1")
        vis = [c for c in p['content'] if c['type'] != 'hiddenToggle']
        if len(vis) > 128:
            problems.append(f"{p['pageDisplayName']}: {len(vis)} options (SkyUI max 128)")
        for c in p['content']:
            if c['type'] not in ('header', 'empty', 'hiddenToggle') and 'help' not in c and c.get('text'):
                if c['type'] != 'text' or c.get('action'):
                    problems.append(f"{p['pageDisplayName']}: no help for {c.get('text')}")
            if c['type'] == 'menu':
                problems.append('menu control (not supported here)')
    return problems


if __name__ == '__main__':
    skies = load_skies(sys.argv[1:] or [SKY_DIR])
    cfg = build(skies)
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / 'config.json').write_text(json.dumps(cfg, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')
    write_ini(OUT / 'settings.ini')
    write_translations(TR_OUT)
    n = sum(len(p['content']) for p in cfg['pages'])
    print(f'config.json: {len(cfg["pages"])} pages, {n} controls; settings.ini: {len(defaults)} keys; '
          f'translations: {len(TR)}; families: {[p for p in skies]}; skies: {sum(map(len, skies.values()))}')
    print('problems:', check(cfg) or 'none')
