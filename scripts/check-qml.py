#!/usr/bin/python3
"""check-qml.py: looks for two mistakes that QML accepts without a word.
- "parent" in animations, timers and other objects that have none: QML then takes the parent of the file's first item.
  Such a line once made the complete taskbar transparent.
- An id with the name of a property in the same file: the name alone then means the object with the id.
  The volume sign once called the loudspeaker "QQuickMouseArea(0x55885a022240)"."""
import re, sys
from pathlib import Path

NO_ITEM = re.compile(r'(Animation|Animator|Behavior|Timer|Connections|Binding|Transition|State|Changes|Shortcut|Component|Process|Settings|Instantiator|QtObject)$')
TEXT = re.compile(r'''//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*'|`(?:\\.|[^`\\])*`''', re.S)  # comments and strings
PART = re.compile(r'''(?P<type>[A-Z][\w.]*)\s*(?:on\s+[\w.]+\s*)?\{|(?P<open>\{)|(?P<close>\})|(?<![\w.])(?P<parent>parent)\b(?!\s*:)''')

source = Path(__file__).resolve().parent.parent / 'packages'
files = sorted(source.rglob('*.qml'))
found = 0


def tell(file, text, at, what):
    global found
    found += 1
    line = text.count('\n', 0, at)
    print(f'{file.relative_to(source)}:{line + 1}: {what}: {text.splitlines()[line].strip()}')


for file in files:
    text, inside = file.read_text(), []
    code = TEXT.sub(lambda m: re.sub(r'[^\n]', ' ', m[0]), text)
    for m in PART.finditer(code):
        if m['type']:
            inside.append(m['type'])
        elif m['open']:
            inside.append(None)
        elif m['close']:
            inside.pop()
        elif NO_ITEM.search(kind := next((k for k in reversed(inside) if k), '')):
            tell(file, text, m.start(), f'"parent" in {kind}')
    ids = set(re.findall(r'\bid:\s*(\w+)', code))
    properties = set(re.findall(r'\bproperty\s+(?!alias\b)\S+\s+(\w+)', code))
    for name in ids & properties:
        for m in re.finditer(rf'(?<![\w.])(?P<before>(?:id:|property\s+\S+)\s+)?{name}\b(?!\s*[.:])', code):
            if not m['before']:
                tell(file, text, m.start(), f'"{name}" is an id and a property')
print(f'QML: {len(files)} files, ' + (f'{found} mistakes' if found else 'all right'))
sys.exit(bool(found))
