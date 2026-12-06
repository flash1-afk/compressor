"""Compressor playground: a small local web UI for the two real programs.

    python ui/server.py            then open http://localhost:8765

The page sends the code you type here; this server writes it to a temporary
.cpr file and runs the project's own compressor-run.exe (phase 1) and
compressor.exe + clang/zig (phase 2). Nothing is simulated in the browser.
Only the Python standard library is used.
"""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
UI = Path(__file__).resolve().parent
EXAMPLES = ROOT / "examples"
PORT = int(os.environ.get("PORT", "8765"))
RUN_TIMEOUT = 5  # seconds; stops endless loops in typed programs
EXE = ".exe" if os.name == "nt" else ""


def find_exe(name):
    for candidate in (ROOT / (name + EXE), ROOT / name):
        if candidate.is_file():
            return str(candidate)
    return None


def find_cc():
    """clang if installed, otherwise the zig the Windows build script uses."""
    # Ubuntu 22.04 ships clang 14, which is too old; there clang-15 or newer is installed by name.
    for name in ("clang", "clang-19", "clang-18", "clang-17", "clang-16", "clang-15"):
        clang = shutil.which(name)
        if clang:
            return [clang]
    llvm = Path(os.environ.get("ProgramFiles", "")) / "LLVM" / "bin" / "clang.exe"
    if llvm.is_file():
        return [str(llvm)]
    zig = shutil.which("zig")
    if zig:
        return [zig, "cc"]
    tools = Path(os.environ.get("LOCALAPPDATA", "")) / "compressor-tools"
    if tools.is_dir():
        hit = next(tools.rglob("zig.exe"), None)
        if hit:
            return [str(hit), "cc"]
    return None


CC = find_cc()


def find_cxx():
    """A C++ compiler for the comparison programs: clang++, g++, or zig c++."""
    for name in ("clang++", "g++"):
        hit = shutil.which(name)
        if hit:
            return [hit]
    if CC and len(CC) == 2:  # zig cc -> zig c++
        return [CC[0], "c++"]
    if CC:
        llvm = Path(CC[0]).with_name("clang++" + EXE)
        if llvm.is_file():
            return [str(llvm)]
    return None


CXX = find_cxx()


def find_jdk():
    """javac and java from PATH, JAVA_HOME, or a usual install folder."""
    javac = shutil.which("javac")
    if javac:
        return javac, shutil.which("java") or str(Path(javac).with_name("java" + EXE))
    homes = [os.environ.get("JAVA_HOME", "")]
    for base in ("ProgramFiles", "LOCALAPPDATA"):
        root = Path(os.environ.get(base, ""))
        for vendor in ("Java", "Eclipse Adoptium", "Microsoft", "Zulu", "Programs"):
            if (root / vendor).is_dir():
                homes += [str(p) for p in sorted((root / vendor).glob("*jdk*"), reverse=True)]
    for home in homes:
        if home and (Path(home) / "bin" / ("javac" + EXE)).is_file():
            b = Path(home) / "bin"
            return str(b / ("javac" + EXE)), str(b / ("java" + EXE))
    return None, None


JAVAC, JAVA = find_jdk()
COMPARE = ROOT / "compare"
LANGS = {
    "compressor": {"label": "Compressor", "dir": EXAMPLES, "ext": ".cpr"},
    "java": {"label": "Java", "dir": COMPARE / "java", "ext": ".java", "capital": True},
    "cpp": {"label": "C++", "dir": COMPARE / "cpp", "ext": ".cpp"},
}
CXX_CACHE = Path(tempfile.gettempdir()) / "compressor-ui-cpp"
JAVA_CACHE = Path(tempfile.gettempdir()) / "compressor-ui-java"


def source_path(lang, name):
    """Java needs the file named after its class, so merge -> Merge.java."""
    info = LANGS[lang]
    stem = name[:1].upper() + name[1:] if info.get("capital") else name
    return info["dir"] / (stem + info["ext"])


def min_size(text, lang):
    """Smallest the file can be by removing only whitespace the language does not need.

    Compressor, Java and C++ need no indentation. Python needs it, so each level keeps one space.
    """
    out = []
    for ln in text.replace("\r\n", "\n").split("\n"):
        body = ln.lstrip(" \t")
        if not body:
            continue
        if lang == "python":
            indent = len(ln) - len(body)
            body = " " * (indent // 4) + body
        out.append(body.rstrip())
    return len("\n".join(out).encode())


def compare_data():
    names = sorted(p.stem for p in EXAMPLES.glob("*.cpr"))
    programs = []
    for name in names:
        entry = {"name": name, "langs": {}}
        for key in LANGS:
            path = source_path(key, name)
            if not path.is_file():
                continue
            text = path.read_text()
            entry["langs"][key] = {
                "file": str(path.relative_to(ROOT)).replace("\\", "/"),
                "bytes": path.stat().st_size,  # the real size on disk
                "lines": len(text.rstrip("\n").split("\n")),
                "min": min_size(text, key),
                "code": text.replace("\r\n", "\n"),
            }
        programs.append(entry)
    return {"programs": programs, "labels": {k: v["label"] for k, v in LANGS.items()},
            "tools": {"java": JAVA, "cpp": " ".join(CXX) if CXX else None}}


def run_compare(name, lang):
    if lang not in LANGS or not name.isidentifier():
        return {"error": "unknown program"}
    path = source_path(lang, name)
    if not path.is_file():
        return {"error": f"{path.name} does not exist"}
    if lang == "compressor":
        exe = find_exe("compressor-run")
        if not exe:
            return {"error": "compressor-run is not built yet"}
        return run([exe, str(path)], ROOT)
    if lang == "java":
        if not JAVAC:
            return {"error": "Java is not installed on this computer (no javac found).\n"
                             "Install a JDK, e.g.  winget install Microsoft.OpenJDK.21\n"
                             "then restart ui/server.py."}
        out_dir = JAVA_CACHE / f"{name}-{int(path.stat().st_mtime)}"
        built = None
        if not (out_dir / (path.stem + ".class")).is_file():
            out_dir.mkdir(parents=True, exist_ok=True)
            built = run([JAVAC, "-d", str(out_dir), str(path)], ROOT, timeout=120)
            if built["code"] != 0:
                built["stderr"] = "Java build failed:\n" + built["stderr"]
                return built
        result = run([JAVA, "-cp", str(out_dir), path.stem], ROOT)
        result["build_ms"] = built["ms"] if built else 0
        return result
    if not CXX:
        return {"error": "no C++ compiler found (clang++, g++ or zig)"}
    CXX_CACHE.mkdir(exist_ok=True)
    binary = CXX_CACHE / f"{name}-{int(path.stat().st_mtime)}{EXE}"
    built = None
    if not binary.is_file():
        built = run(CXX + ["-O1", str(path), "-o", str(binary)], ROOT, timeout=180)
        if built["code"] != 0:
            built["stderr"] = "C++ build failed:\n" + built["stderr"]
            return built
    result = run([str(binary)], ROOT)
    result["build_ms"] = built["ms"] if built else 0
    return result


def run(cmd, cwd, timeout=RUN_TIMEOUT):
    start = time.perf_counter()
    try:
        p = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, timeout=timeout)
        out, err, code = p.stdout, p.stderr, p.returncode
        timed_out = False
    except subprocess.TimeoutExpired as e:
        out = (e.stdout or b"").decode() if isinstance(e.stdout, bytes) else (e.stdout or "")
        err = f"stopped after {timeout} s (the program may loop forever)"
        code, timed_out = None, True
    ms = round((time.perf_counter() - start) * 1000, 1)
    return {"stdout": out.replace("\r\n", "\n"), "stderr": err.replace("\r\n", "\n"),
            "code": code, "ms": ms, "timed_out": timed_out}


def squeezed_size(code):
    """Bytes once indentation and blank lines are removed (Compressor needs neither)."""
    lines = [ln.strip() for ln in code.replace("\r\n", "\n").split("\n")]
    return len("\n".join(ln for ln in lines if ln).encode())


def interpret(work, src):
    exe = find_exe("compressor-run")
    if not exe:
        return {"error": "compressor-run is not built yet; run build.ps1 or make"}
    return run([exe, src.name], work)


def compile_native(work, src):
    exe = find_exe("compressor")
    if not exe:
        return {"error": "compressor is not built yet; run build.ps1 or make"}
    gen = run([exe, src.name, "-o", "program.ll"], work)
    result = {"compile": gen, "ir": ""}
    ll = work / "program.ll"
    if gen["code"] != 0 or not ll.is_file():
        return result
    result["ir"] = ll.read_text()
    if not CC:
        result["error"] = "no clang or zig found, so the IR could not be linked"
        return result
    binary = work / ("program" + EXE)
    link = run(CC + ["program.ll", "-o", binary.name, "-Wno-override-module"], work, timeout=120)
    result["link"] = link
    if link["code"] != 0:
        return result
    result["native"] = run([str(binary)], work)
    return result


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        sys.stderr.write("[ui] " + fmt % args + "\n")

    def send_json(self, obj, status=200):
        body = json.dumps(obj).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path in ("/", "/index.html"):
            body = (UI / "index.html").read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        elif self.path == "/api/examples":
            items = [{"name": p.stem, "code": p.read_text()} for p in sorted(EXAMPLES.glob("*.cpr"))]
            self.send_json({"examples": items, "cc": " ".join(CC) if CC else None})
        elif self.path == "/api/compare":
            self.send_json(compare_data())
        else:
            self.send_error(404)

    def do_POST(self):
        length = int(self.headers.get("Content-Length", "0"))
        req = json.loads(self.rfile.read(length) or b"{}")
        if self.path == "/api/compare/run":
            self.send_json(run_compare(str(req.get("name", "")), str(req.get("lang", ""))))
            return
        if self.path != "/api/run":
            self.send_error(404)
            return
        code = req.get("code", "")
        mode = req.get("mode", "interpret")
        with tempfile.TemporaryDirectory(prefix="compressor-ui-") as tmp:
            work = Path(tmp)
            src = work / "program.cpr"
            src.write_text(code)
            reply = {"size": len(code.replace("\r\n", "\n").encode()),
                     "squeezed": squeezed_size(code)}
            if mode in ("interpret", "both"):
                reply["interp"] = interpret(work, src)
            if mode in ("compile", "both"):
                reply["aot"] = compile_native(work, src)
        self.send_json(reply)


if __name__ == "__main__":
    os.chdir(ROOT)
    server = ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
    print(f"Compressor playground on http://localhost:{PORT}  (native linker: {' '.join(CC) if CC else 'none'})")
    server.serve_forever()
