/* Copyright (c) 2013-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "mongoobjgenerator.h"
#include "filewriter.h"
#include "global.h"
#include "projectfilegenerator.h"
#include <tfnamespace.h>
#include <QPair>
#include <QRegularExpression>
#ifndef Q_CC_MSVC
#include <unistd.h>
#endif

constexpr auto MONGOOBJECT_HEADER_TEMPLATE = R"(
#pragma once
#include <TMongoObject>
#include <QSharedData>


class T_MODEL_EXPORT %clsname%Object : public TMongoObject, public QSharedData {
public:
%fields%
    enum PropertyIndex {
%indexes%    };

    virtual QString collectionName() const override { return QStringLiteral("%collection%"); }
    virtual QString objectId() const override { return _id; }
    virtual QString &objectId() override { return _id; }

private:
    Q_OBJECT
%properties%};

)";

constexpr auto MONGOOBJECT_HEADER_UPDATE_TEMPLATE = R"(
%header%
%fields%
    enum PropertyIndex {
%indexes%    };

    virtual QString collectionName() const override { return QStringLiteral("%collection%"); }
    virtual QString objectId() const override { return _id; }
    virtual QString &objectId() override { return _id; }

private:
    Q_OBJECT
%properties%};

)";

constexpr auto MONGOOBJECT_PROPERTY_TEMPLATE = "    Q_PROPERTY(%type% %name% READ get%name% WRITE set%name%)\n"
                                               "    T_DEFINE_PROPERTY(%type%, %name%)\n";

const QRegularExpression rxstart(R"(\{\s*public\s*:)");


MongoObjGenerator::MongoObjGenerator(const QString &model) :
    _collectionName(model)
{
    _modelName = fieldNameToEnumName(model);
}


QString MongoObjGenerator::mongoObjectFilePath(const QString &dstDir) const
{
    return QDir(dstDir + "/mongoobjects").filePath(_modelName.toLower() + "object.h");
}


QString MongoObjGenerator::generate(const QString &dstDir)
{
    QString mobjpath = mongoObjectFilePath(dstDir);
    QFileInfo fi(mobjpath);

    if (fi.exists()) {
        updateMongoObject(mobjpath);
    } else {
        QDir dir = fi.dir();
        if (!dir.exists()) {
            dir.mkpath(".");
        }
        createMongoObject(mobjpath);
    }

    return QLatin1String("mongoobjects/") + QFileInfo(mobjpath).fileName();
}


static QStringList generateCode(const QList<QPair<QString, QMetaType::Type>> &fieldList)
{
    QString params, enums, macros;

    for (QListIterator<QPair<QString, QMetaType::Type>> it(fieldList); it.hasNext();) {
        const QPair<QString, QMetaType::Type> &p = it.next();
        QString typeName = QString::fromLatin1(QMetaType(p.second).name());
        params += QString("    %1 %2;\n").arg(typeName, p.first);
        macros += replaceholder(MONGOOBJECT_PROPERTY_TEMPLATE, PlaceholderList {{"type", typeName}, {"name", p.first}});
        QString estr = fieldNameToEnumName(p.first);
        enums += (enums.isEmpty()) ? QString("        %1 = 0,\n").arg(estr) : QString("        %1,\n").arg(estr);
    }

    return QStringList() << params << enums << macros;
}


bool MongoObjGenerator::createMongoObject(const QString &path)
{
    _fields << qMakePair(QString("_id"), QMetaType::QString)
           << qMakePair(QString("createdAt"), QMetaType::QDateTime)
           << qMakePair(QString("updatedAt"), QMetaType::QDateTime)
           << qMakePair(QString("lockRevision"), QMetaType::Int);

    QStringList code = generateCode(_fields);
    const PlaceholderList replaceList = {
        {"clsname", _modelName},
        {"fields", code[0]},
        {"indexes", code[1]},
        {"properties", code[2]},
        {"collection", _collectionName},
    };
    QString output = replaceholder(MONGOOBJECT_HEADER_TEMPLATE, replaceList);
    // Writes to a file
    return FileWriter(path).write(output, false);
}


static QList<QPair<QString, QMetaType::Type>> getFieldList(const QString &filePath)
{
    QList<QPair<QString, QMetaType::Type>> ret;
    const QRegularExpression rxend("(\\n[\\t\\r ]*\\n|\\senum\\s)");
    const QRegularExpression rx("\\s([a-zA-Z0-9_<>]+)\\s+([a-zA-Z0-9_]+)\\s*;");

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qCritical("file open error: %s", qUtf8Printable(filePath));
        std::exit(1);
    }

    QString src = QString::fromUtf8(file.readAll().data());
    auto stmatch = rxstart.match(src, 0);
    if (!stmatch.hasMatch()) {
        qCritical("parse error");
        std::exit(1);
    }

    int pos = stmatch.capturedEnd();
    auto endmatch = rxend.match(src, pos);
    int end = endmatch.capturedEnd();

    while (pos < end) {
        auto match = rx.match(src, pos);
        if (!match.hasMatch()) {
            break;
        }

        int type = QMetaType::fromName(match.captured(1).toLatin1()).id();
        QString var = match.captured(2);
        if (type != QMetaType::UnknownType && var.toLower() != "id")
            ret << QPair<QString, QMetaType::Type>(var, (QMetaType::Type)type);
        pos = match.capturedEnd();
    }
    return ret;
}


bool MongoObjGenerator::updateMongoObject(const QString &path)
{
    QFile file(path);

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qCritical("file open error: %s", qUtf8Printable(path));
        std::exit(1);
    }

    QString src = QString::fromUtf8(file.readAll().data());
    QString headerpart;

    auto match = rxstart.match(src, 0);
    if (match.hasMatch()) {
        int pos = match.capturedEnd();
        headerpart = src.mid(0, pos);
    }

    _fields = getFieldList(path);
    QStringList prop = generateCode(_fields);
    const PlaceholderList replaceList = {
        {"fields", prop[0]},
        {"indexes", prop[1]},
        {"properties", prop[2]},
        {"collection", _collectionName},
        {"header", headerpart},  // Last, because users may have written a placeholder in it
    };
    QString output = replaceholder(MONGOOBJECT_HEADER_UPDATE_TEMPLATE, replaceList);
    // Writes to a file
    return FileWriter(path).write(output, true);
}


int MongoObjGenerator::primaryKeyIndex() const
{
    if (_fields.isEmpty()) {
        qCritical("Mongo file not generated");
        return -1;
    }

    for (int i = 0; i < _fields.count(); ++i) {
        if (_fields[i].first == "_id")
            return i;
    }
    return -1;
}


int MongoObjGenerator::autoValueIndex() const
{
    return primaryKeyIndex();
}


int MongoObjGenerator::lockRevisionIndex() const
{
    if (_fields.isEmpty()) {
        qCritical("Mongo file not generated");
        return -1;
    }

    for (int i = 0; i < _fields.count(); ++i) {
        QString var = fieldNameToVariableName(_fields[i].first);
        if (var == "lockRevision")
            return i;
    }
    return -1;
}
