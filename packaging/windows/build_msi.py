"""Build a dual-context Windows Installer database with an embedded cabinet."""
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import uuid
import xml.etree.ElementTree as ET
from wizard import add_wizard

UPGRADE = "91C4D23F-D928-46B6-91C2-68CC134D861E"

def guid(text):
    return str(uuid.uuid5(uuid.UUID(UPGRADE), text)).upper()

def ident(prefix, name):
    return prefix + hashlib.sha256(name.encode()).hexdigest()[:30]

def build(payload, dest, version):
    sub = ET.SubElement
    numeric = version.split("-")[0]
    root = ET.Element("Wix", xmlns="http://schemas.microsoft.com/wix/2006/wi")
    product = sub(root,"Product", Id=guid(version), Name="Leditor", Language="1033",
                  Manufacturer="Leditor", Version=numeric, UpgradeCode=UPGRADE)
    sub(product,"Package",InstallerVersion="500",Compressed="yes")
    sub(product,"Media",Id="1",Cabinet="leditor.cab",EmbedCab="yes")
    for key,val in [("ALLUSERS","2"),("MSIINSTALLPERUSER","1"),("UILANG","en")]:
        sub(product,"Property",Id=key,Value=val)
    up = sub(product,"Upgrade",Id=UPGRADE)
    sub(up,"UpgradeVersion",Minimum="0.0.0",Maximum=numeric,IncludeMaximum="no",Property="OLDERPRODUCTS")
    sub(up,"UpgradeVersion",Minimum=numeric,IncludeMinimum="no",OnlyDetect="yes",Property="NEWERPRODUCT")
    sub(product,"Condition",Message="A newer version of Leditor is installed.").text="NOT NEWERPRODUCT"
    seq=sub(product,"InstallExecuteSequence")
    sub(seq,"RemoveExistingProducts",After="InstallInitialize").text="OLDERPRODUCTS"
    target=sub(product,"Directory",Id="TARGETDIR",Name="SourceDir")
    sub(target,"Directory",Id="ProgramMenuFolder",Name="Programs")
    apps=sub(target,"Directory",Id="ProgramFiles64Folder",Name="PFiles64")
    directories={Path("."):sub(apps,"Directory",Id="INSTALLDIR",Name="Leditor Desktop")}
    feature=sub(product,"Feature",Id="Editor",Title="Leditor",Level="1")
    with tempfile.TemporaryDirectory(dir=payload.parent) as temporary:
        tmp=Path(temporary)
        for p in sorted(payload.rglob("*")):
            rel=p.relative_to(payload)
            name=rel.as_posix()
            parent=directories[rel.parent]
            if p.is_dir():
                directories[rel]=sub(parent,"Directory",Id=ident("D",name),Name=p.name)
                continue
            cid=ident("C",name)
            comp=sub(parent,"Component",Id=cid,Guid=guid(name),Win64="yes")
            file=sub(comp,"File",Id=ident("F",name),Name=p.name,KeyPath="yes",Source=os.path.relpath(p,tmp))
            if name=="bin/leditor.exe":
                sub(file,"Shortcut",Id="StartShortcut",Directory="ProgramMenuFolder",Name="Leditor",Advertise="yes",WorkingDirectory=parent.get("Id"))
            sub(feature,"ComponentRef",Id=cid)
        source=tmp/"package.wxs"
        ET.ElementTree(root).write(source,encoding="utf-8",xml_declaration=True)
        subprocess.run(["wixl","-a","x64","-o",str(dest),source.name],cwd=tmp,check=True)
        add_wizard(tmp,dest)

if __name__=="__main__":
    build(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve(),sys.argv[3])
