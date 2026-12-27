#pragma once
#include <QDir>
#include <QPair>
#include <QString>
#include <QVariant>


class ControllerGenerator {
public:
    ControllerGenerator(const QString &controller, const QList<QPair<QString, QMetaType::Type>> &fields, int pkIdx, int lockRevIdx);
    ControllerGenerator(const QString &controller, const QStringList &actions);
    ~ControllerGenerator() { }
    bool generate(const QString &dstDir) const;

private:
    static QString generateIdString(const QString &id, int type);

    QString _controllerName;
    QString _tableName;
    QStringList _actionList;
    QList<QPair<QString, QMetaType::Type>> _fieldList;
    int _primaryKeyIndex {0};
    int _lockRevIndex {0};

    friend class ApiControllerGenerator;
};
