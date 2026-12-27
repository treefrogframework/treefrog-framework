#pragma once
#include "generator.h"
#include <QDir>
#include <QPair>
#include <QStringList>
#include <QVariant>


class OtamaGenerator : public Generator {
public:
    OtamaGenerator(const QString &view, const QList<QPair<QString, QMetaType::Type>> &fields, int pkIdx, int autoValIdx);
    virtual ~OtamaGenerator() {}
    bool generate(const QString &dstDir) const override;

protected:
    QStringList generateViews(const QString &dstDir) const;

private:
    QString _viewName;
    QList<QPair<QString, QMetaType::Type>> _fieldList;
    int _primaryKeyIndex {0};
    int _autoValueIndex {0};
};

