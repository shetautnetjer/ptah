"""Host-side literal search of pinned Git blobs. Read-only and opt-in."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sqlite3
import stat
import os
import subprocess
import sys
import tempfile

CAP = 4 * 1024 * 1024


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def encode(obj):
    return json.dumps(obj, sort_keys=True, separators=(",", ":"), ensure_ascii=True).encode()


def git(*args):
    return subprocess.run(["git","--no-replace-objects","--literal-pathspecs",*args],
                          capture_output=True,check=True,timeout=15).stdout


def cell(value):
    if isinstance(value,bytes):
        return ["blob",value.hex()]
    if isinstance(value,float):
        return ["real",value.hex()]
    if value is None:
        return ["null"]
    return ["integer" if isinstance(value,int) else "text",value]


def table_bytes(blob,table):
    """Trusted, self-contained SQLite snapshots only. No user SQL or views."""
    require(re.fullmatch("[A-Za-z_][A-Za-z0-9_]{0,62}",table),"invalid table")
    require(blob.startswith(b"SQLite format 3\x00") and blob[18:20]==b"\x01\x01",
            "need standalone SQLite snapshot in rollback journal format")
    db = sqlite3.connect(":memory:")
    try:
        db.deserialize(blob)
        db.execute("PRAGMA trusted_schema=OFF")
        db.execute("PRAGMA query_only=ON")
        db.setlimit(sqlite3.SQLITE_LIMIT_LENGTH,CAP)
        db.set_progress_handler(lambda: 1, 5000000)
        kind = db.execute("SELECT type FROM pragma_table_list WHERE schema='main' AND name=?",
                          (table,)).fetchall()
        require(kind==[("table",)],"need one ordinary table")
        cur = db.execute(f'SELECT * FROM main."{table}"')
        header = encode([table,[c[0] for c in cur.description]])
        size, lines = len(header)+1, []
        for row in cur:
            line = encode([cell(v) for v in row])
            size += len(line)+1
            require(size<=CAP and len(lines)<50000,"table too large")
            lines.append(line)
        return b"\n".join([header,*sorted(lines)])+b"\n"
    finally:
        db.close()


def capture(oid, paths, table=None):
    require(re.fullmatch("[0-9a-f]{40}",oid),"full commit SHA required")
    require(git("cat-file","-t",oid).strip()==b"commit","not a commit")
    require(0<len(paths)<=64 and len(paths)==len(set(paths)), "invalid file selection")
    require(table is None or len(paths)==1,"use one SQLite file")
    entries, streams, size = [], [], 0
    for path in sorted(paths):
        require(path and path==Path(path).as_posix() and ".." not in Path(path).parts
                and not Path(path).is_absolute(),"root-relative file required")
        out = git("ls-tree","-z","--full-tree",oid,"--",path)
        require(out.count(b"\0")==1,"missing or ambiguous path")
        meta, actual = out[:-1].split(b"\t",1)
        mode, kind, obj = meta.decode().split()
        require(mode in ("100644","100755") and kind=="blob" and actual==path.encode(),
                "expected regular file")
        size += int(git("cat-file","-s",obj))
        require(size<=CAP,"selection too large")
        blob = git("cat-file","blob",obj)
        data = table_bytes(blob,table) if table is not None else blob
        require(b"\x00" not in data,"binary input")
        data.decode("utf-8")
        entries.append(dict(path=path,mode=mode,oid=obj,sha256=digest(blob),
                            stream_sha256=digest(data)))
        streams.append((path,data))
    identity = dict(format=1,commit=oid,table=table,entries=entries)
    return identity,streams


def checkpoint(identity,epoch):
    records = "".join(f"record file{i} text s:{entry['stream_sha256']}\n"
                      for i,entry in enumerate(identity["entries"]))
    return f"checkpoint 1 {epoch} {digest(encode(identity))}\n".encode()+records.encode()


def bounded_file(path, limit):
    require(path.is_file(), "regular file required")
    with path.open("rb") as source:
        require(stat.S_ISREG(os.fstat(source.fileno()).st_mode), "regular file required")
        data = source.read(limit+1)
    require(len(data)<=limit, "file exceeds input limit")
    return data


def verified_search(binary, binary_sha256, baseline, seal, identity, streams, needle):
    require(binary.is_absolute() and digest(baseline)==seal,"untrusted checkpoint or executable")
    require(needle and len(needle)<=256 and not any(c in needle for c in "\n\r\x00"),
            "expected nonempty single-line literal")
    require(len(streams)==len(identity["entries"]) and all(
        path==entry["path"] and digest(data)==entry["stream_sha256"]
        for (path,data),entry in zip(streams,identity["entries"])),"stream drift")
    image = bounded_file(binary, 64*1024*1024)
    require(digest(image)==binary_sha256, "untrusted verifier digest")
    # Only use the checked bytes. The caller's path may change at any time.
    with tempfile.TemporaryDirectory() as d:
        program = Path(d).resolve() / ("verifier.exe" if os.name=="nt" else "verifier")
        with program.open("xb") as dest:
            require(dest.write(image)==len(image), "incomplete verifier copy")
        program.chmod(0o500)
        def write(name,content):
            path = Path(d)/name
            path.write_bytes(content)
            return path
        result = subprocess.run([program,"--run",write("q.ptah",b"ptah 1\nretain pinned\nemit pinned\n"),
            write("empty",b""),"--retain",write("baseline",baseline),
            write("observed",checkpoint(identity,2)),"2","same"],capture_output=True,timeout=15)
        require(result.returncode==0,"checkpoint withheld")
        row = json.loads(result.stdout)
        require(row["claim"]=="pinned" and row["verdict"]=="verified"
                and re.fullmatch("[0-9a-f]{64}",row["receipt"]),"missing receipt")
    matches = []
    for path,data in streams:
        found = subprocess.run(["rg","--no-config","--fixed-strings","--text","--json",
                                "--no-unicode","--",needle,"-"],input=data,
                               capture_output=True,timeout=15)
        require(found.returncode in (0,1),"ripgrep error")
        for event in found.stdout.splitlines():
            item = json.loads(event)
            if item["type"]=="match":
                require(len(matches)<10000,"too many matched lines")
                info = item["data"]
                line = info["lines"]["text"]
                require(needle in line,"search result mismatch")
                matches.append(dict(path=path,line=info["line_number"],text=line.removesuffix("\r\n").removesuffix("\n")))
    return dict(binary_sha256=binary_sha256,commit=identity["commit"],table=identity["table"],input_receipt=row["receipt"],
                query=needle,matches=matches)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("mode",choices=["pin","find"])
    p.add_argument("commit")
    p.add_argument("paths",nargs="+")
    p.add_argument("--table")
    p.add_argument("--binary",type=Path)
    p.add_argument("--binary-sha256")
    p.add_argument("--baseline",type=Path)
    p.add_argument("--seal")
    p.add_argument("--literal")
    a = p.parse_args()
    identity,streams = capture(a.commit,a.paths,a.table)
    if a.mode=="pin":
        data = checkpoint(identity,1)
        print(digest(data),file=sys.stderr)
        sys.stdout.buffer.write(data)
    else:
        require(a.baseline and a.binary and a.binary_sha256 and a.seal and a.literal,"missing host arguments")
        baseline = bounded_file(a.baseline, 65536)
        print(json.dumps(verified_search(a.binary,a.binary_sha256,baseline,a.seal,
                                         identity,streams,a.literal)))


if __name__=="__main__":
    try:
        main()
    except (ValueError,KeyError,TypeError,OSError,sqlite3.Error,subprocess.SubprocessError) as e:
        print("Withheld:",e,file=sys.stderr)
        sys.exit(1)
