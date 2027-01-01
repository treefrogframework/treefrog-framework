/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "servicegenerator.h"
#include "filewriter.h"
#include "global.h"
#include "projectfilegenerator.h"
#include "modelgenerator.h"
#include "tableschema.h"
#include <tfnamespace.h>
#include <QtCore>


constexpr auto SERVICE_HEADER_FILE_TEMPLATE = R"(
#pragma once
#include <TGlobal>

class THttpRequest;
class TSession;


class T_MODEL_EXPORT %clsname%Service {
public:
    void index();
    void show(%arg%);
    %type% create(THttpRequest &request);
    void edit(TSession &session, %arg%);
    int save(THttpRequest &request, TSession &session, %arg%);
    bool remove(%arg%);
};

)";


constexpr auto SERVICE_SOURCE_FILE_TEMPLATE = R"(
#include "%name%service.h"
#include "objects/%name%.h"
#include <TreeFrogModel>


void %clsname%Service::index()
{
    auto %varname%List = %clsname%::getAll();
    texport(%varname%List);
}

void %clsname%Service::show(%arg%)
{
    auto %varname% = %clsname%::get(%id%);
    texport(%varname%);
}

%type% %clsname%Service::create(THttpRequest &request)
{
    auto %varname% = request.formItems("%varname%");
    auto model = %clsname%::create(%varname%);

    if (model.isNull()) {
        QString error = "Failed to create.";
        texport(error);
        texport(%varname%);
        return %erres%;
    }

    QString notice = "Created successfully.";
    tflash(notice);
    return model.%id%();
}

void %clsname%Service::edit(TSession& session, %arg%)
{
    auto model = %clsname%::get(%id%);
    if (!model.isNull()) {
%code1%        auto %varname% = model.toVariantMap();
        texport(%varname%);
    }
}

int %clsname%Service::save(THttpRequest &request, TSession &session, %arg%)
{
%code2%    auto model = %clsname%::get(%id%%rev%);

    if (model.isNull()) {
        QString error = "Original data not found. It may have been updated/removed by another transaction.";
        tflash(error);
        return 0;
    }

    auto %varname% = request.formItems("%varname%");
    model.setProperties(%varname%);
    if (!model.save()) {
        texport(%varname%);
        QString error = "Failed to update.";
        texport(error);
        return -1;
    }

    QString notice = "Updated successfully.";
    tflash(notice);
    return 1;
}

bool %clsname%Service::remove(%arg%)
{
    auto %varname% = %clsname%::get(%id%);
    return %varname%.remove();
}

)";

const QMap<int, QString> errorValue = {
    {QMetaType::Int, "-1"},
    {QMetaType::UInt, "-1"},
    {QMetaType::LongLong, "-1"},
    {QMetaType::ULongLong, "-1"},
    {QMetaType::Double, "-1"},
    {QMetaType::QByteArray, "QByteArray()"},
    {QMetaType::QString, "QString()"},
    {QMetaType::QDate, "QDate()"},
    {QMetaType::QTime, "QTime()"},
    {QMetaType::QDateTime, "QDateTime()"},
};


ServiceGenerator::ServiceGenerator(const QString &service, const QList<QPair<QString, QMetaType::Type>> &fields, int pkIdx, int lockRevIdx) :
    _serviceName(service), _fieldList(fields), _pkIndex(pkIdx), _lockRevIndex(lockRevIdx)
{
}


bool ServiceGenerator::generate(const QString &dstDir) const
{
    QDir dir(dstDir);
    QStringList files;
    FileWriter fwh(dir.filePath(_serviceName.toLower() + "service.h"));
    FileWriter fws(dir.filePath(_serviceName.toLower() + "service.cpp"));

    if (_fieldList.isEmpty()) {
        qCritical("Incorrect parameters.");
        return false;
    }

    QPair<QString, QMetaType::Type> pair;
    if (_pkIndex < 0) {
        return false;
    } else {
        pair = _fieldList[_pkIndex];
    }

    // Generates a controller source code
    QString sessInsertStr;
    QString sessGetStr;
    QString revStr;
    QString varName = enumNameToVariableName(_serviceName);

    if (_lockRevIndex >= 0) {
        sessInsertStr = QString("        session.insert(\"%1_lockRevision\", model.lockRevision());\n").arg(varName);
        sessGetStr = QString("    int rev = session.value(\"%1_lockRevision\").toInt();\n").arg(varName);
        revStr = QLatin1String(", rev");
    }

    PlaceholderList replaceList = {
        {"name", _serviceName.toLower()},
        {"clsname", _serviceName},
        {"varname", varName},
        {"arg", ModelGenerator::createParam(pair.second, pair.first)},
        {"id", fieldNameToVariableName(pair.first)},
        {"type", QString::fromLatin1(QMetaType(pair.second).name())},
        {"code1", sessInsertStr},
        {"code2", sessGetStr},
        {"rev", revStr},
        {"erres", errorValue.value(pair.second)},
    };

    // Generates a service header file
    QString code = replaceholder(headerFileTemplate(), replaceList);
    fwh.write(code, false);
    files << fwh.fileName();

    // Generates a service source file
    code = replaceholder(sourceFileTemplate(), replaceList);
    fws.write(code, false);
    files << fws.fileName();

    // Generates a project file
    ProjectFileGenerator progen(dir.filePath("models.pro"));
    return progen.add(files);
}


QString ServiceGenerator::headerFileTemplate() const
{
    return QLatin1String(SERVICE_HEADER_FILE_TEMPLATE);
}


QString ServiceGenerator::sourceFileTemplate() const
{
    return QLatin1String(SERVICE_SOURCE_FILE_TEMPLATE);
}
