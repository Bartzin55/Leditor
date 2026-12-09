// SPDX-License-Identifier: GPL-3.0-or-later
// Filesystem regression checks operate only in a temporary directory.
#include "../native/file_ops.h"
#include <QCoreApplication>
#include <cstdio>
#include <cstdlib>
#ifndef Q_OS_WIN
#include <sys/stat.h>
#endif

static void check(bool ok,const char *what) {
    if (!ok) { std::fprintf(stderr,"%s\n",what); std::exit(1); }
}
static QByteArray read(const QString &path) {
    QFile file(path);
    check(file.open(QIODevice::ReadOnly),"read test file");
    return file.readAll();
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    QTemporaryDir temp;
    check(temp.isValid(),"temporary directory");
    const auto src=temp.filePath("project"), dst=temp.filePath("copy");
    QDir dir(src);
    check(dir.mkpath("nested"),"nested test directory");
    const auto item=dir.filePath("nested/content.txt");
    QFile original(item);
    check(original.open(QIODevice::WriteOnly|QIODevice::NewOnly) && original.write("a\0b",3)==3,"test input");
    original.close();
    check(!fileops::transfer(src,dir.filePath("nested/copy"),false).isEmpty(),"reject recursive copy");
    check(!fileops::transfer(src,dir.filePath("nested/sub"),true).isEmpty(),"reject recursive move");
    check(fileops::transfer(src,dst,false).isEmpty(),"copy directory");
    const auto copy=QDir(dst).filePath("nested/content.txt");
    check(read(copy)==QByteArray("a\0b",3),"copy retains bytes");
    check(!fileops::transfer(item,copy,true).isEmpty() && QFileInfo::exists(item),"collision leaves source intact");
    check(fileops::duplicatePath(copy).endsWith("/content-2.txt"),"numbered copy");
    check(!fileops::validName("../escape") && !fileops::validName(".."),"invalid names");
    check(fileops::rebased(item,src,dst)==copy,"updated child path");
    check(fileops::rebased(src+"-old/f",src,dst)==src+"-old/f","sibling prefix is unrelated");
#ifndef Q_OS_WIN
    const auto dangling=temp.filePath("occupied-link");
    check(QFile::link(temp.filePath("missing"),dangling),"dangling link fixture");
    check(!fileops::transfer(item,dangling,true).isEmpty() && QFileInfo(dangling).isSymLink(),
          "a dangling destination is never overwritten");
    const auto fifo=dir.filePath("pipe");
    check(::mkfifo(QFile::encodeName(fifo).constData(),0600)==0,"special file fixture");
    const auto incomplete=temp.filePath("incomplete");
    check(!fileops::transfer(src,incomplete,false).isEmpty() && !QFileInfo::exists(incomplete)
          && read(item)==QByteArray("a\0b",3),"failed recursive copy leaves the original and no partial destination");
    check(QFile::remove(fifo),"remove test fifo");
    const auto alias=temp.filePath("alias");
    check(QFile::link(dir.filePath("nested"),alias),"symlink fixture");
    check(!fileops::transfer(src,QDir(alias).filePath("back"),false).isEmpty(),"reject indirect recursive copy");
#endif
    check(fileops::transfer(src,temp.filePath("moved"),true).isEmpty() && !QFileInfo::exists(src),"exclusive rename");
    return 0;
}
