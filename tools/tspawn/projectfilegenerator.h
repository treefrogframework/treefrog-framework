#pragma once
#include <QStringList>


class ProjectFileGenerator {
public:
    ProjectFileGenerator(const QString &path) :
        _filePath(path) { }
    QString path() const { return _filePath; }
    bool exists() const;
    bool add(const QStringList &files) const;
    bool remove(const QStringList &files) const;

private:
    QString _filePath;
};

