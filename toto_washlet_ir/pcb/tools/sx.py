"""Minimal S-expression reader/writer for KiCad files."""
import re

class Q(str):
    """A quoted string atom."""

_tok = re.compile(r'\s*(?:(\()|(\))|"((?:[^"\\]|\\.)*)"|([^\s()"]+))')

def parse(text):
    pos, stack, cur = 0, [], None
    n = len(text)
    while True:
        m = _tok.match(text, pos)
        if not m:
            break
        pos = m.end()
        if m.group(1):
            new = []
            if cur is not None:
                cur.append(new); stack.append(cur)
            cur = new
        elif m.group(2):
            if not stack:
                return cur
            cur = stack.pop()
        elif m.group(3) is not None:
            cur.append(Q(m.group(3).replace('\\n', '\n').replace('\\"', '"').replace('\\\\', '\\')))
        else:
            cur.append(m.group(4))
    return cur

def dump(node, ind=0):
    pad = "\t" * ind
    if not isinstance(node, list):
        return atom(node)
    if all(not isinstance(c, list) for c in node):
        return "(" + " ".join(atom(c) for c in node) + ")"
    out = "(" + " ".join(atom(c) for c in node if not isinstance(c, list) and node.index(c) == 0)
    first = True
    parts = []
    head = []
    i = 0
    while i < len(node) and not isinstance(node[i], list):
        head.append(atom(node[i])); i += 1
    s = "(" + " ".join(head)
    for c in node[i:]:
        s += "\n" + pad + "\t" + dump(c, ind + 1)
    s += "\n" + pad + ")"
    return s

def atom(a):
    if isinstance(a, Q):
        return '"' + a.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n') + '"'
    return str(a)

def find(node, key):
    return [c for c in node if isinstance(c, list) and c and c[0] == key]

def first(node, key):
    r = find(node, key)
    return r[0] if r else None
