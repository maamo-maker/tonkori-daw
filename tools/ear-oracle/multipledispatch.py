"""A minimal stand-in for the multipledispatch package, enough to run the EBU ADM Renderer as a test oracle."""
import inspect

class Dispatcher:
    def __init__(self, name):
        self.name, self.funcs = name, []
    def add(self, types, f):
        self.funcs.append((types, f))
    def register(self, *types):
        def deco(f):
            self.add(types, f)
            return f
        return deco
    def _pick(self, args):
        for types, f in self.funcs:
            if len(types) == len(args) and all(isinstance(a, t) for a, t in zip(args, types)):
                return f
        raise NotImplementedError("%s: no match for %s" % (self.name, [type(a).__name__ for a in args]))
    def __call__(self, *args, **kw):
        return self._pick(args)(*args, **kw)

class MethodDispatcher(Dispatcher):
    def __get__(self, inst, owner):
        if inst is None:
            return self
        return lambda *args, **kw: self._pick(args)(inst, *args, **kw)

def dispatch(*types, **_):
    ns = inspect.currentframe().f_back.f_locals
    def deco(f):
        params = list(inspect.signature(f).parameters)
        existing = ns.get(f.__name__)
        d = existing if isinstance(existing, Dispatcher) else (MethodDispatcher(f.__name__) if params and params[0] == "self" else Dispatcher(f.__name__))
        d.add(types, f)
        return d
    return deco
