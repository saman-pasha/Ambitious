#!/usr/bin/python3 -I
"""cicilang through a cache of compiled units, shared by every tree of Ambitious on this machine.

A unit's compile (`... -MMD -MP -MF D -MT T -c src/X.c -o O', as the Makefile writes it) is known by the compiler, its flags
and the bytes of every file it read: those its .d names and, where one of them is include/amb.pl, the generator and every
contract, which the macros read (and the names of the rules files, which a contract's check looks for). When a tree asks for a unit that some tree has compiled from the same bytes, the object and
the .d are copied, the paths in the .d made this tree's. Anything else is compiled by the real compiler, and kept when it
ended well, said nothing, and no file it read changed meanwhile. Two trees that ask for one unit at one time compile it once.

A test's program (`T.c, objects, -o PROGRAM') is made in two steps, its own unit through the cache, then the link.
Every other command goes to the real compiler as it is. CICACHE_OFF=1: all of them do.

An entry says which compiler made its object: `pinned', the one toolchain/pins names, or `fast', the copy with the cures of
its slow places, whose objects are the pinned one's byte for byte. A front end of the pinned compiler (main's builds) may take
an object of the fast one, and then puts the files it was made from into CACHE/queue, where audit.py compiles them again.
"""
import fcntl
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REAL = open(HERE + "/bin/cache-real").read().strip()
BY = open(HERE + "/bin/cache-by").read().strip()
CACHE = open(HERE + "/bin/cache-at").read().strip()
COMPILER = open(HERE + "/bin/cache-id").read().strip()
# the compiler's library by every name it goes by here: this copy's, and those of the copies whose objects are the same
LIBS = [HERE + "/library/"] + [x for x in open(HERE + "/bin/cache-libs").read().split() if x != HERE + "/library/"]
MACROS = "include/amb.pl"
TURNS = 4       # units compiled at one time on this machine, whichever tree they are of
GENERATOR = ["include/amb.pl", "include/amb.pl.h", "prolog/amb/gen_c.pl", "prolog/amb/contract.pl", "prolog/amb/gen_schema.pl"]


def real(args):
    os.execv(REAL, [REAL] + args)


def log(root, what, how, t0):
    with open(CACHE + "/log", "a") as f:
        f.write("%s %s %s %s %.1f\n" % (time.strftime("%H:%M:%S", time.gmtime()), os.path.basename(root), what, how, time.time() - t0))


class Command:
    """a command line, its parts told apart; ok when it is one of the two shapes above"""

    def __init__(self, args):
        self.flags, self.inputs, self.at = [], [], {}
        self.c = False
        i = 0
        while i < len(args):
            a = args[i]
            if a in ("-o", "-MF", "-MT", "-I"):
                if i + 1 >= len(args) or a in self.at:
                    self.flags.append("?")
                    break
                self.at[a] = args[i + 1]
                i += 2
                continue
            if a == "-c":
                self.c = True
            elif a in ("-MMD", "-MP"):
                self.at[a] = True
            elif a.startswith("-") and not a.startswith("-l"):
                self.flags.append(a)
            else:
                self.inputs.append(a)
            i += 1
        cs = [x for x in self.inputs if x.endswith(".c")]
        self.src = cs[0] if len(cs) == 1 else None
        known = all(f == "--no-kb" or f.startswith("--target=") or f in ("-O0", "-O1", "-O2", "-O3") for f in self.flags)
        self.unit = known and self.c and self.src and len(self.inputs) == 1 and all(k in self.at for k in ("-o", "-MF", "-MT", "-I", "-MMD", "-MP"))
        self.program = known and not self.c and self.src and len(self.inputs) > 1 and set(self.at) == {"-o", "-I"} and \
            all(x == self.src or x.endswith(".o") or x.startswith("-l") for x in self.inputs)


def digest(path, seen={}):
    if path not in seen:
        try:
            with open(path, "rb") as f:
                seen[path] = hashlib.sha256(f.read()).hexdigest()
        except OSError:
            seen[path] = None
    return seen[path]


def put(path, data):
    tmp = "%s.%d.new" % (path, os.getpid())
    with open(tmp, "wb") as f:
        f.write(data)
    os.replace(tmp, path)


def read_deps(root, text):
    """the files a .d names, the tree's own by their place in it; none of the compiler's library, which is the compiler's"""
    names = []
    for f in text.replace("\\\n", " ").split("\n")[0].split(":", 1)[1].split():
        p = os.path.normpath(os.path.join(root, f))
        if any(p.startswith(lib) for lib in LIBS):
            continue
        names.append(p[len(root) + 1:] if p.startswith(root + "/") else p)
    if MACROS in names:
        names += GENERATOR + sorted("contracts/" + x for x in os.listdir(root + "/contracts") if x.endswith(".pl"))
    return sorted(set(names))


def lookup(root, key, contracts):
    """the entry whose every file is, byte for byte, this tree's"""
    try:
        with open(CACHE + "/units/" + key) as f:
            entries = [json.loads(x) for x in f.read().split("\n") if x.strip()]
    except OSError:
        return None
    for e in sorted(reversed(entries), key=lambda e: e["by"] != "pinned"):
        fs = e["files"]
        if all(digest(os.path.join(root, f)) == h for f, h in fs.items()):
            if MACROS in fs and (sorted(f for f in fs if f.startswith("contracts/")) != contracts or e["rules"] != rules_of(root)):
                continue
            if os.path.exists(CACHE + "/objects/" + e["object"] + ".o"):
                return e
    return None


def ask_audit(root, cmd, e):
    """the files an object of the fast compiler was made from, set aside for the pinned one"""
    to = CACHE + "/queue/" + e["object"]
    if os.path.exists(to) or os.path.exists(CACHE + "/audited/" + e["object"]):
        return
    tmp = "%s.%d.new" % (to, os.getpid())
    for f in e["files"]:
        if not f.startswith("/"):
            os.makedirs(os.path.dirname(tmp + "/tree/" + f), exist_ok=True)
            shutil.copyfile(os.path.join(root, f), tmp + "/tree/" + f)
    for f in e["rules"]:
        os.makedirs(os.path.dirname(tmp + "/tree/" + f), exist_ok=True)
        open(tmp + "/tree/" + f, "w").close()
    with open(tmp + "/unit.json", "w") as f:
        json.dump({"src": cmd.src, "flags": cmd.flags, "target": cmd.at["-MT"]}, f)
    try:
        os.rename(tmp, to)
    except OSError:
        shutil.rmtree(tmp, ignore_errors=True)


def take(root, cmd, e):
    if BY == "pinned" and e["by"] != "pinned":
        ask_audit(root, cmd, e)
    base = CACHE + "/objects/" + e["object"]
    with open(base + ".d") as f:
        d = f.read()
    put(cmd.at["-MF"], d.replace("@TARGET@", cmd.at["-MT"]).replace("@LIB@/", HERE + "/library/").replace("@ROOT@/", root + "/").encode())
    with open(base + ".o", "rb") as f:
        put(cmd.at["-o"], f.read())


def compile_unit(root, cmd, args, waits=True):
    """a unit, from the cache or by the real compiler: the exit status. waits: until it is its turn (a test's own unit, whose
    compile has less time, does not)"""
    t0 = time.time()
    key, contracts = key_of(root, cmd), contracts_of(root)
    e = lookup(root, key, contracts)
    if e:
        take(root, cmd, e)
        log(root, cmd.src, "taken:" + e["by"], t0)
        return 0
    os.makedirs(CACHE + "/locks", exist_ok=True)
    with open(CACHE + "/locks/" + key, "w") as lock:
        held = False
        while time.time() - t0 < 300:      # another tree compiles it: its object may do for this one
            try:
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
                held = True
                break
            except OSError:
                time.sleep(0.2)
        if time.time() - t0 > 0.2:
            digest.__defaults__[0].clear()
            e = lookup(root, key, contracts)
            if e:
                take(root, cmd, e)
                log(root, cmd.src, "waited-and-taken:" + e["by"], t0)
                return 0
        mine = turn() if waits else None
        t1 = time.time()
        r = subprocess.run([REAL] + args, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, preexec_fn=lambda: os.nice(5))
        if mine:
            mine.close()
        sys.stdout.buffer.write(r.stdout)
        sys.stdout.flush()
        sys.stderr.buffer.write(r.stderr)
        sys.stderr.flush()
        if r.returncode == 0 and not r.stdout and not r.stderr and held:
            try:
                keep(root, cmd, key, t1, BY)
                log(root, cmd.src, "compiled", t0)
            except (OSError, IndexError, ValueError) as x:
                log(root, cmd.src, "compiled-not-kept:%s" % type(x).__name__, t0)
        else:
            log(root, cmd.src, "compiled-not-kept:%s" % ("exit-%d" % r.returncode if r.returncode else "said-something" if held else "no-lock"), t0)
        return r.returncode if r.returncode >= 0 else 1


def turn():
    """one of the machine's few turns to compile (a lock held until this process ends): more compiles at once finish no sooner,
    and the tests beside them run out of their time. Waited for five minutes at most, then compiled all the same"""
    os.makedirs(CACHE + "/turns", exist_ok=True)
    t0 = time.time()
    while time.time() - t0 < 300:
        for i in range(TURNS):
            f = open("%s/turns/%d" % (CACHE, i), "w")
            try:
                fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
                return f
            except OSError:
                f.close()
        time.sleep(0.25)
    return None


def key_of(root, cmd):
    flags = sorted(cmd.flags) + ["-I " + ("@ROOT@/include" if os.path.realpath(cmd.at["-I"]) == root + "/include" else cmd.at["-I"])]
    h = hashlib.sha256()
    for part in [COMPILER] + flags + [cmd.src, digest(os.path.join(root, cmd.src)) or "none"]:
        h.update(part.encode() + b"\0")
    return h.hexdigest()


def contracts_of(root):
    return sorted("contracts/" + x for x in os.listdir(root + "/contracts") if x.endswith(".pl"))


def rules_of(root):
    return sorted("prolog/amb/rules/" + x for x in os.listdir(root + "/prolog/amb/rules") if x.endswith(".pl"))


def seed(root, by):
    """what a tree has built with one compiler, into the cache: each unit whose object is newer than every file its compile
    read; where the cache has the unit from the other compiler, the two objects are compared"""
    new = old = stale = 0
    differ = []
    for d, _, fs in sorted(os.walk(root + "/build/obj")):
        for f in sorted(fs):
            if not f.endswith(".o"):
                continue
            o = os.path.join(d, f)[len(root) + 1:]
            unit = o[len("build/obj/"):-2]
            cmd = Command(os.environ["AMB_CICILANG_FLAGS"].split() + ["-MMD", "-MP", "-MF", o[:-2] + ".d", "-MT", o, "-c", "src/%s.c" % unit, "-o", o])
            try:
                key = key_of(root, cmd)
                e = lookup(root, key, contracts_of(root))
                if e:
                    old += 1
                    with open(CACHE + "/objects/" + e["object"] + ".o", "rb") as x, open(o, "rb") as y:
                        if x.read() != y.read():
                            differ.append("%s (%s's)" % (unit, e["by"]))
                    if e["by"] == by or by != "pinned":
                        continue
                keep(root, cmd, key, os.stat(o).st_mtime, by)
                new += 1
            except (OSError, IndexError, ValueError):
                stale += 1
    print("the cache: %d units more, %d it had (%s), %d of this tree not current" % (
        new, old, "DIFFERENT: " + ", ".join(differ) if differ else "each the same, byte for byte", stale))


def keep(root, cmd, key, t1, by):
    with open(cmd.at["-MF"]) as f:
        d = f.read()
    names = read_deps(root, d)
    digest.__defaults__[0].clear()
    files = {f: digest(os.path.join(root, f)) for f in names}
    if None in files.values() or any(os.stat(os.path.join(root, f)).st_mtime >= t1 - 0.05 for f in names):   # the clock of files runs some ms behind
        raise ValueError("a file changed while it was read")
    with open(cmd.at["-o"], "rb") as f:
        o = f.read()
    if not o:
        raise ValueError("no object")
    for lib in LIBS:
        d = d.replace(lib, "@LIB@/")
    d = d.replace(root + "/", "@ROOT@/").replace(cmd.at["-MT"], "@TARGET@")
    rules = rules_of(root) if MACROS in names else []
    name = hashlib.sha256((by + key + json.dumps([files, rules], sort_keys=True)).encode()).hexdigest()
    for sub in ("objects", "units"):
        os.makedirs(CACHE + "/" + sub, exist_ok=True)
    put(CACHE + "/objects/" + name + ".d", d.encode())
    put(CACHE + "/objects/" + name + ".o", o)
    with open(CACHE + "/units/" + key, "a") as f:
        f.write(json.dumps({"by": by, "object": name, "src": cmd.src, "files": files, "rules": rules}, sort_keys=True) + "\n")


def main():
    args = sys.argv[1:]
    root = os.environ.get("AMB_ROOT", "")
    root = os.path.realpath(root) if root else ""
    if os.environ.get("CICACHE_OFF") or os.environ.get("CICILANG_LANG") or os.environ.get("CICILANG_GOAL") or not root or os.getcwd() != root or not os.path.isdir(root + "/contracts"):
        real(args)
    if len(args) == 2 and args[0] == "--cache-seed" and args[1] in ("pinned", "fast"):
        seed(root, args[1])
        sys.exit(0)
    cmd = Command(args)
    if cmd.unit:
        sys.exit(compile_unit(root, cmd, args))
    if cmd.program:
        out = cmd.at["-o"]
        o, d = out + ".unit.o", out + ".unit.d"
        one = cmd.flags + ["-I", cmd.at["-I"], "-MMD", "-MP", "-MF", d, "-MT", o, "-c", cmd.src, "-o", o]
        r = compile_unit(root, Command(one), one, waits=False)
        if r:
            sys.exit(r)
        r = subprocess.run([REAL] + cmd.flags + ["-I", cmd.at["-I"]] + [o if x == cmd.src else x for x in cmd.inputs] + ["-o", out], stdin=subprocess.DEVNULL).returncode
        for f in (o, d):
            os.unlink(f)
        sys.exit(r if r >= 0 else 1)
    real(args)


if __name__ == "__main__":
    main()
