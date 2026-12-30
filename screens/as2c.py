"""A small ActionScript 2 compiler for our additions to the game's screens. The source is written with Python's syntax:
functions, local variables, if/else, while, attributes, x[i], lists, calls, new_Name(...) for `new Name(...)`, + - * / comparisons, and/or/not. `this` is ActionScript's own."""
import ast, struct
def op(c, d=b''): return bytes([c]) + (struct.pack('<H', len(d)) + d if c >= 0x80 else b'')
def push(v):
    if v is None: d = b'\2'
    elif isinstance(v, bool): d = bytes([5, v])
    elif isinstance(v, int): d = b'\7' + struct.pack('<i', v)
    elif isinstance(v, float): r = struct.pack('<d', v); d = b'\6' + r[4:] + r[:4]
    else: d = b'\0' + v.encode() + b'\0'
    return op(0x96, d)
def jump(n): return op(0x99, struct.pack('<h', n))
def jif(n): return op(0x9d, struct.pack('<h', n))
BIN = {ast.Add: 0x47, ast.Sub: 0x0b, ast.Mult: 0x0c, ast.Div: 0x0d}
def ex(n):
    if isinstance(n, ast.Constant): return push(n.value)
    if isinstance(n, ast.Name): return push(n.id) + op(0x1c)
    if isinstance(n, ast.Attribute): return ex(n.value) + push(n.attr) + op(0x4e)
    if isinstance(n, ast.Subscript): return ex(n.value) + ex(n.slice) + op(0x4e)
    if isinstance(n, ast.List): return b''.join(ex(a) for a in reversed(n.elts)) + push(len(n.elts)) + op(0x42)
    if isinstance(n, ast.BinOp): return ex(n.left) + ex(n.right) + op(BIN[type(n.op)])
    if isinstance(n, ast.UnaryOp):
        if isinstance(n.op, ast.Not): return ex(n.operand) + op(0x12)
        return push(-n.operand.value)
    if isinstance(n, ast.Compare):
        a, b, o = ex(n.left), ex(n.comparators[0]), type(n.ops[0])
        return {ast.Eq: a + b + op(0x49), ast.NotEq: a + b + op(0x49) + op(0x12), ast.Lt: a + b + op(0x48), ast.Gt: a + b + op(0x67)}[o]
    if isinstance(n, ast.BoolOp):
        r = ex(n.values[0])
        for v in n.values[1:]: t = op(0x17) + ex(v); r += op(0x4c) + (op(0x12) if isinstance(n.op, ast.And) else b'') + jif(len(t)) + t
        return r
    if isinstance(n, ast.Call):
        r = b''.join(ex(a) for a in reversed(n.args)) + push(len(n.args))
        if isinstance(n.func, ast.Attribute): return r + ex(n.func.value) + push(n.func.attr) + op(0x52)
        if n.func.id.startswith('new_'): return r + push(n.func.id[4:]) + op(0x40)
        return r + push(n.func.id) + op(0x3d)
    raise SyntaxError(ast.dump(n))
def func(n):
    c = body(n.body); d = b'\0' + struct.pack('<H', len(n.args.args)) + b''.join(a.arg.encode() + b'\0' for a in n.args.args) + struct.pack('<H', len(c))
    return op(0x9b, d) + c
def st(n):
    if isinstance(n, ast.Expr): return ex(n.value) + op(0x17)
    if isinstance(n, ast.Assign):
        t = n.targets[0]
        if isinstance(t, ast.Name): return push(t.id) + ex(n.value) + op(0x3c)
        return ex(t.value) + (ex(t.slice) if isinstance(t, ast.Subscript) else push(t.attr)) + ex(n.value) + op(0x4f)
    if isinstance(n, ast.FunctionDef): return push(n.name) + func(n) + op(0x3c)
    if isinstance(n, ast.Return): return (ex(n.value) if n.value else push(None)) + op(0x3e)
    if isinstance(n, ast.If):
        a, b = body(n.body), body(n.orelse)
        if b: a += jump(len(b))
        return ex(n.test) + op(0x12) + jif(len(a)) + a + b
    if isinstance(n, ast.While):
        t, b = ex(n.test) + op(0x12), body(n.body); return t + jif(len(b) + 5) + b + jump(-(len(t) + 5 + len(b) + 5))
    if isinstance(n, ast.Pass): return b''
    raise SyntaxError(ast.dump(n))
def body(l): return b''.join(map(st, l))
def compile(src): return body(ast.parse(src).body)
