import copy, os
from sx import parse, find, first, Q
SYM = "/Applications/KiCad/KiCad.app/Contents/SharedSupport/symbols"
_cache = {}

def lib(name):
    if name not in _cache:
        _cache[name] = parse(open(os.path.join(SYM, name + ".kicad_sym")).read())
    return _cache[name]

def raw(libname, sym):
    for s in find(lib(libname), "symbol"):
        if s[1] == sym:
            return s
    raise KeyError(f"{libname}:{sym}")

def load(libname, sym):
    """Return a flattened copy named Lib:Sym, ready for lib_symbols."""
    s = copy.deepcopy(raw(libname, sym))
    ext = first(s, "extends")
    if ext:
        parent = load(libname, ext[1])
        pname = ext[1]
        body = [c for c in parent[2:] if not (isinstance(c, list) and c[0] == "property")]
        props = {p[1]: p for p in find(parent, "property")}
        for p in find(s, "property"):
            props[p[1]] = p
        new = ["symbol", Q(sym)]
        for c in body:
            if isinstance(c, list) and c[0] == "symbol":
                c[1] = Q(c[1].replace(pname, sym, 1))
            if isinstance(c, list) and c[0] in ("extends",):
                continue
            new.append(c)
        # properties go before the unit sub-symbols
        idx = next((i for i, c in enumerate(new) if isinstance(c, list) and c[0] == "symbol"), len(new))
        new[idx:idx] = list(props.values())
        s = new
    s[1] = Q(f"{libname}:{sym}")
    return s

def pins(symnode):
    out = {}
    for sub in find(symnode, "symbol"):
        for p in find(sub, "pin"):
            at = first(p, "at")
            num = first(p, "number")[1]
            out[str(num)] = dict(x=float(at[1]), y=float(at[2]), a=int(float(at[3])) if len(at) > 3 else 0,
                                 name=str(first(p, "name")[1]), type=p[1], length=float(first(p, "length")[1]))
    return out
