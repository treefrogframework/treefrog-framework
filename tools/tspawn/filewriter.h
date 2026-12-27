#pragma once
#include <QString>


class FileWriter {
public:
    FileWriter(const QString &filePath = QString());
    bool write(const QString &data, bool overwrite) const;
    QString fileName() const;
    void setFilePath(const QString &path) { _filepath = path; }
    QString filePath() const { return _filepath; }

private:
    bool write(const QString &data) const;
    QString _filepath;
};

