#!/usr/bin/env python3
"""Publishes Storage Adapter on GitHub: pushes main and the version tag, then creates the release
with the notes of CHANGELOG.md and the package attached.

    python3 tools/publish_github.py            # asks for the token, hidden
    python3 tools/publish_github.py --dry-run  # shows what it would do, sends nothing

The token is asked at a hidden prompt and kept in memory only: it is never written to the git
configuration, the keychain, a file or the command line of a process (git gets it through a
temporary askpass helper that reads it from this process's environment, deleted at the end).
Needs a repository created empty on GitHub (no README, licence or .gitignore) and a fine-grained
token limited to it, with Contents: read and write.
"""
import argparse, getpass, json, os, re, stat, subprocess, sys, tempfile, urllib.error, urllib.request
from pathlib import Path

OWNER, REPO = "shadowmedicis", "storageadapter-dsm"
ROOT = Path(__file__).resolve().parent.parent
API = f"https://api.github.com/repos/{OWNER}/{REPO}"
ABOUT = "Health of SAS HBA and RAID cards (LSI / Broadcom, Dell PERC, HPE, Adaptec, Areca) inside Synology DSM 7"


def version():
    return re.search(r"^VERSION\s*\?=\s*(\S+)", (ROOT / "Makefile").read_text(), re.M).group(1)


def notes(v):
    text = (ROOT / "CHANGELOG.md").read_text()
    m = re.search(r"^## " + re.escape(v) + r"\b[^\n]*\n(.*?)(?=^## |\Z)", text, re.M | re.S)
    if not m:
        sys.exit(f"no '## {v}' section in CHANGELOG.md")
    return m.group(1).strip() + "\n"


def call(method, url, token, body=None, data=None, ctype="application/json"):
    req = urllib.request.Request(url, method=method, data=data if data is not None else (json.dumps(body).encode() if body is not None else None))
    req.add_header("Authorization", "Bearer " + token)
    req.add_header("Accept", "application/vnd.github+json")
    req.add_header("X-GitHub-Api-Version", "2022-11-28")
    req.add_header("User-Agent", "storageadapter-publish")
    if req.data is not None:
        req.add_header("Content-Type", ctype)
    try:
        with urllib.request.urlopen(req, timeout=300) as r:
            raw = r.read()
            return r.status, json.loads(raw) if raw else {}
    except urllib.error.HTTPError as e:
        raw = e.read()
        try:
            return e.code, json.loads(raw)
        except ValueError:
            return e.code, {"message": raw.decode(errors="replace")}


def git(*args, env=None):
    r = subprocess.run(["git", *args], cwd=ROOT, env=env, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f"git {' '.join(args)} failed:\n{r.stderr.strip()}")
    return r.stdout.strip()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dry-run", action="store_true")
    a = ap.parse_args()
    v = version()
    tag = "v" + v
    spk = ROOT / f"build/spk/storageadapter_x64-7.1_{v}-1.spk"
    if not spk.exists():
        sys.exit(f"{spk.relative_to(ROOT)} is missing: make spk REV=1")
    if git("status", "--porcelain"):
        sys.exit("the working tree has uncommitted changes: commit them first")
    if git("rev-parse", "--abbrev-ref", "HEAD") != "main":
        sys.exit("check out main first")
    authors = set(git("log", "main", "--format=%an <%ae>").splitlines())
    if authors != {f"{OWNER} <{OWNER}@users.noreply.github.com>"}:
        sys.exit(f"unexpected commit authors on main: {authors}")
    if not git("tag", "-l", tag):
        sys.exit(f"tag {tag} is missing: git tag -a {tag} -m 'Storage Adapter {v}'")
    body = notes(v)
    print(f"Repository  https://github.com/{OWNER}/{REPO}\nPush        main and {tag} ({git('rev-parse', '--short', 'main')})\n"
          f"Release     Storage Adapter {v}, asset {spk.name} ({spk.stat().st_size} bytes)\n--- notes ---\n{body}")
    if a.dry_run:
        return
    token = getpass.getpass("GitHub token (hidden, not stored): ").strip()
    if not token:
        sys.exit("no token")

    st, repo = call("GET", API, token)
    if st != 200:
        sys.exit(f"cannot reach {OWNER}/{REPO} ({st}): {repo.get('message')}. Create it first, empty, and check the token's repository access.")

    # push through a temporary askpass helper: the token never appears in a command line or a file
    with tempfile.TemporaryDirectory() as d:
        helper = Path(d) / "askpass.sh"
        helper.write_text('#!/bin/sh\ncase "$1" in Username*) echo x-access-token ;; *) printf "%s\\n" "$STA_PUBLISH_TOKEN" ;; esac\n')
        helper.chmod(stat.S_IRWXU)
        env = dict(os.environ, GIT_ASKPASS=str(helper), STA_PUBLISH_TOKEN=token, GIT_TERMINAL_PROMPT="0")
        url = f"https://github.com/{OWNER}/{REPO}.git"
        git("-c", "credential.helper=", "push", url, "main", tag, env=env)
    print("pushed main and", tag)

    call("PATCH", API, token, {"description": ABOUT, "homepage": f"https://github.com/{OWNER}/{REPO}/releases", "has_wiki": False})
    call("PUT", API + "/topics", token, {"names": ["synology", "dsm", "spk", "lsi", "broadcom", "hba", "megaraid", "storcli", "sas", "raid"]})

    st, rel = call("GET", f"{API}/releases/tags/{tag}", token)
    if st == 404:
        st, rel = call("POST", API + "/releases", token, {"tag_name": tag, "name": f"Storage Adapter {v}", "body": body, "draft": False, "prerelease": False, "make_latest": "true"})
        if st != 201:
            sys.exit(f"release not created ({st}): {rel.get('message')}")
    if not any(x.get("name") == spk.name for x in rel.get("assets", [])):
        up = f"https://uploads.github.com/repos/{OWNER}/{REPO}/releases/{rel['id']}/assets?name={spk.name}"
        st, asset = call("POST", up, token, data=spk.read_bytes(), ctype="application/octet-stream")
        if st != 201:
            sys.exit(f"package not attached ({st}): {asset.get('message')}")
    print("release:", rel["html_url"])


if __name__ == "__main__":
    main()
