"""Stage the offline Windows runtime from the same dependencies as install.ps1."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
from bundle_windows import bundle

def stage(args):
    root = args.output
    root.mkdir(parents=True, exist_ok=False)
    bin_dir = root / "bin"
    bin_dir.mkdir()
    shutil.copy2(args.exe, bin_dir / "leditor.exe")
    system = None
    if args.import_libs:
        system = lambda n: n.lower() == "bcryptprimitives.dll" or (args.import_libs / ("lib" + Path(n.lower()).stem + ".a")).exists()
    bundle(args.prefix, bin_dir, args.objdump, system)
    for old, new in [("share","share"), ("ssl","etc/ssl"), ("gio","lib/gio"), ("gdk-pixbuf-2.0","lib/gdk-pixbuf-2.0")]:
        if (bin_dir / old).exists():
            (root / new).parent.mkdir(exist_ok=True, parents=True)
            shutil.move(bin_dir / old, root / new)
    subprocess.run([args.schemas, str(root / "share/glib-2.0/schemas")], check=True)
    shutil.copytree(ROOT / "LICENSES", root / "licenses")
    shutil.copy2(ROOT / "LICENSE", root / "licenses/Leditor.txt")
    shutil.copytree(args.prefix / "share/licenses", root / "licenses/msys2")
    if hashlib.sha256(args.pdf.read_bytes()).hexdigest() != "73cc0de638ac2095e7445bf56a38200a5b7c7ca0e9f4ba144598f2457377ac08":
        raise ValueError("Unexpected PDFium archive")
    with tarfile.open(args.pdf) as archive:
        for entry in archive:
            path = Path(entry.name)
            if entry.isfile() and (path.as_posix()=="bin/pdfium.dll" or path.parts[0].upper().startswith(("LICENSE","NOTICE"))):
                dest = bin_dir/path.name if path.name=="pdfium.dll" else root/"licenses/pdfium"/path
                dest.parent.mkdir(exist_ok=True,parents=True)
                dest.write_bytes(archive.extractfile(entry).read())
    marker = root / "share/leditor/msi-runtime"
    marker.parent.mkdir(exist_ok=True)
    marker.touch()
    assert (bin_dir/"pdfium.dll").is_file()

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    for key in ("prefix","output","exe","pdf"):
        parser.add_argument(key,type=Path)
    parser.add_argument("--objdump")
    parser.add_argument("--import-libs",type=Path)
    parser.add_argument("--schemas",default="glib-compile-schemas")
    stage(parser.parse_args())
