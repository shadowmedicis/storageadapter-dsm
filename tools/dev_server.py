#!/usr/bin/env python3
"""Development server for the UI harness (ui/dev/index.html).

Builds the simulated adapters (tools/fake_hw.py), seeds demo history (tools/mkdemo.py), runs
the root helper (development build: unprivileged) and the monitor against them, serves ui/
and runs the web API as a real CGI. The engine must be a DEV=1 build.

usage: dev_server.py STA_BINARY [port] [--scenario mockup|overheat|degraded|vendors] [--speed N] [--no-demo] [--no-helper]
                     [--missing storcli,ssacli,...]  (tools left uninstalled, to show the "install the tools for my cards" flow)
"""
import argparse, os, shutil, subprocess, sys, tempfile, threading, time
from http.server import ThreadingHTTPServer, SimpleHTTPRequestHandler
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import fake_hw  # noqa: E402

ap = argparse.ArgumentParser()
ap.add_argument("binary"); ap.add_argument("port", nargs="?", type=int, default=8766)
ap.add_argument("--unit-disabled", action="store_true", help="unit installed but not enabled at boot (banner)")
ap.add_argument("--scenario", default="mockup"); ap.add_argument("--speed", type=float, default=1.0)
ap.add_argument("--no-demo", action="store_true"); ap.add_argument("--no-helper", action="store_true")
ap.add_argument("--missing", default="")
ap.add_argument("--cables", default="", help='JSON of cable choices, e.g. {"<card id>|C0": "bp8087"}')
A = ap.parse_args()
STA = os.path.abspath(A.binary)
WORK = Path(tempfile.mkdtemp(prefix="sta-dev-"))
ENV = dict(os.environ, STA_SYSROOT=str(WORK), STA_HELPER_DIR=str(WORK / "helper"), STA_ROOT_DIR=str(WORK / "root"),
           STA_STORCLI=str(WORK / "bin/storcli64"), STA_KMSG=str(WORK / "kmsg"), STA_SHARE=str(ROOT / "share"),
           STA_NOTIFY_LOG=str(WORK / "notify.log"), STA_VAR=str(WORK / "var"), STA_DEV_NOAUTH="1",
           STA_TOOLS_ROOT=str(WORK), STA_TOOL_SSACLI=str(WORK / "bin/ssacli"), STA_TOOL_ARCCONF=str(WORK / "bin/arcconf"),
           STA_TOOL_CLI64=str(WORK / "bin/cli64"), STA_TOOL_SMARTCTL=str(WORK / "bin/smartctl"), STA_FW_INDEX_URL="file://" + str(ROOT / "share/firmware-index.json"))
(WORK / "INFO").write_text('package="storageadapter"\nversion="0.1.0-2"\n')   # the build installed, as DSM writes it
ENV["STA_INFO"] = str(WORK / "INFO")
if A.unit_disabled:
    ENV["STA_UNIT"] = "disabled"
for _t in filter(None, A.missing.split(",")):
    ENV["STA_STORCLI" if _t in ("storcli", "perccli") else "STA_TOOL_" + _t.upper()] = str(WORK / "absent" / _t)


class Handler(SimpleHTTPRequestHandler):
    def __init__(self, *a, **k):
        super().__init__(*a, directory=str(ROOT / "ui"), **k)

    def translate_path(self, path):
        if path.split("?")[0] == "/":
            return str(ROOT / "ui/dev/index.html")
        return super().translate_path(path)

    def cgi(self, body=b""):
        query = self.path.split("?", 1)[1] if "?" in self.path else ""
        env = dict(ENV, REQUEST_METHOD=self.command, QUERY_STRING=query, CONTENT_LENGTH=str(len(body)))
        out = subprocess.run([STA, "cgi"], input=body, capture_output=True, env=env).stdout
        head, _, payload = out.partition(b"\r\n\r\n")
        self.send_response(int(head.split()[1]))
        for line in head.split(b"\r\n")[1:]:
            k, _, v = line.decode().partition(": ")
            if k.lower() in ("content-type", "content-disposition"):
                self.send_header(k, v)
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)

    def do_GET(self):
        if self.path.startswith("/dev/slow"):   # answers late: holds the page's load event (screenshots in real time)
            ms = int(self.path.split("ms=", 1)[1]) if "ms=" in self.path else 5000
            time.sleep(min(ms, 30000) / 1000)
            self.send_response(204)
            self.end_headers()
            return None
        return self.cgi() if self.path.startswith("/api.cgi") else super().do_GET()

    def do_POST(self):
        if self.path.startswith("/api.cgi"):
            return self.cgi(self.rfile.read(int(self.headers.get("Content-Length") or 0)))
        self.send_error(404)

    def log_message(self, *a):
        pass


def ticker():
    while True:
        time.sleep(5)
        fake_hw.tick(WORK, 5, A.speed)


def io_ticker():
    while True:   # disk traffic every second, for the live bandwidth
        fake_hw.tick_io(WORK, 1)
        time.sleep(1)


def main():
    fake_hw.build(WORK, A.scenario)
    (WORK / "var").mkdir()
    if A.cables:
        (WORK / "var/settings.json").write_text('{"cables": ' + A.cables + '}\n')
    if not A.no_demo:
        subprocess.run([sys.executable, str(ROOT / "tools/mkdemo.py"), str(WORK / "var")], check=True)
    procs = []
    if not A.no_helper:
        procs.append(subprocess.Popen([STA, "helper"], env=ENV))
        time.sleep(0.5)
    procs.append(subprocess.Popen([STA, "monitor", "--var", str(WORK / "var")], env=ENV))
    threading.Thread(target=ticker, daemon=True).start()
    threading.Thread(target=io_ticker, daemon=True).start()
    try:
        print(f"http://localhost:{A.port}/  (simulated adapters in {WORK}, scenario {A.scenario})", flush=True)
        ThreadingHTTPServer(("0.0.0.0", A.port), Handler).serve_forever()
    finally:
        for p in procs:
            p.terminate()
        shutil.rmtree(WORK, ignore_errors=True)


if __name__ == "__main__":
    main()
