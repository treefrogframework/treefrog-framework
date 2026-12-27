/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "sqlobjgenerator.h"
#include "filewriter.h"
#include "global.h"
#include "tableschema.h"
#include <tfnamespace.h>

constexpr auto SQLOBJECT_HEADER_TEMPLATE = "#pragma once\n"
                                           "#include <TSqlObject>\n"
                                           "#include <QSharedData>\n"
                                           "\n\n"
                                           "class T_MODEL_EXPORT %1Object : public TSqlObject, public QSharedData {\n"
                                           "public:\n";

constexpr auto SQLOBJECT_PROPERTY_TEMPLATE = "    Q_PROPERTY(%1 %2 READ get%2 WRITE set%2)\n"
                                             "    T_DEFINE_PROPERTY(%1, %2)\n";

constexpr auto SQLOBJECT_FOOTER_TEMPLATE = "};\n"
                                           "\n";


static bool isNumericType(const QString &typeName)
{
    int typeId = QMetaType::fromName(typeName.toLatin1()).id();

    switch (typeId) {
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::Long:
    case QMetaType::LongLong:
    case QMetaType::Short:
    case QMetaType::Char:
    case QMetaType::UChar:
    case QMetaType::SChar:
    case QMetaType::ULong:
    case QMetaType::ULongLong:
    case QMetaType::UShort:
    case QMetaType::Double:
    case QMetaType::Float:
        return true;
    default:
        return false;
    }
}


inline bool isBoolType(const QString &typeName)
{
    return (QMetaType::fromName(typeName.toLatin1()).id() == QMetaType::Bool);
}


SqlObjGenerator::SqlObjGenerator(const QString &model, const QString &table) :
    _tableSch(new TableSchema(table))
{
    _modelName = (!model.isEmpty()) ? model : fieldNameToEnumName(table);
}


SqlObjGenerator::~SqlObjGenerator()
{
    delete _tableSch;
}


QString SqlObjGenerator::generate(const QString &dstDir)
{
    QList<QPair<QString, QString>> fieldList = _tableSch->getFieldList();
    if (fieldList.isEmpty()) {
        qCritical("table not found, %s", qUtf8Printable(_tableSch->tableName()));
        return QString();
    }

    QString output;

    // Header part
    output += QString(SQLOBJECT_HEADER_TEMPLATE).arg(_modelName);
    QListIterator<QPair<QString, QString>> it(fieldList);
    while (it.hasNext()) {
        const QPair<QString, QString> &p = it.next();
        if (isNumericType(p.second)) {
            output += QString("    %1 %2 {0};\n").arg(p.second, p.first);
        } else if (isBoolType(p.second)) {
            output += QString("    %1 %2 {false};\n").arg(p.second, p.first);
        } else {
            output += QString("    %1 %2;\n").arg(p.second, p.first);
        }
    }

    // enum part
    output += QLatin1String("\n    enum PropertyIndex {\n");
    it.toFront();
    const QPair<QString, QString> &p = it.next();
    output += QString("        %1 = 0,\n").arg(fieldNameToEnumName(p.first));
    while (it.hasNext()) {
        const QPair<QString, QString> &p = it.next();
        output += QString("        %1,\n").arg(fieldNameToEnumName(p.first));
    }
    output += QLatin1String("    };\n\n");

    // primaryKeyIndex() method
    output += QLatin1String("    int primaryKeyIndex() const override { return ");
    QString pkName = _tableSch->primaryKeyFieldName();
    if (pkName.isEmpty()) {
        output += QLatin1String("-1; }\n");
    } else {
        output += fieldNameToEnumName(pkName);
        output += QLatin1String("; }\n");
    }

    // auto-value field, for example auto-increment value
    output += QLatin1String("    int autoValueIndex() const override { return ");
    QString autoValue = _tableSch->autoValueFieldName();
    if (autoValue.isEmpty()) {
        output += QLatin1String("-1; }\n");
    } else {
        output += fieldNameToEnumName(autoValue);
        output += QLatin1String("; }\n");
    }

    // tableName() method
    output += QLatin1String("    QString tableName() const override { return QStringLiteral(\"");
    output += _tableSch->tableName();
    output += QLatin1String("\"); }\n\n");

    // Property macros part
    output += QLatin1String("private:    /*** Don't modify below this line ***/\n    Q_OBJECT\n");
    it.toFront();
    while (it.hasNext()) {
        const QPair<QString, QString> &p = it.next();
        output += QString(SQLOBJECT_PROPERTY_TEMPLATE).arg(p.second, p.first);
    }

    // Footer part
    output += SQLOBJECT_FOOTER_TEMPLATE;

    // Writes to a file
    QDir dst = QDir(dstDir).filePath("sqlobjects");
    FileWriter fw(dst.filePath(_modelName.toLower() + "object.h"));
    fw.write(output, false);
    return QLatin1String("sqlobjects/") + fw.fileName();
}


QList<QPair<QString, QMetaType::Type>> SqlObjGenerator::fieldList() const
{
    return _tableSch->getFieldTypeList();
}


int SqlObjGenerator::primaryKeyIndex() const
{
    return _tableSch->primaryKeyIndex();
}


int SqlObjGenerator::autoValueIndex() const
{
    return _tableSch->autoValueIndex();
}


int SqlObjGenerator::lockRevisionIndex() const
{
    return _tableSch->lockRevisionIndex();
}
