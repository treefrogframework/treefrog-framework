/* Copyright (c) 2010-2021, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "controllergenerator.h"
#include "filewriter.h"
#include "global.h"
#include "projectfilegenerator.h"
#include "tableschema.h"
#include <tfnamespace.h>
#include <QtCore>

constexpr auto CONTROLLER_HEADER_FILE_TEMPLATE = R"(
#pragma once
#include "applicationcontroller.h"


class T_CONTROLLER_EXPORT %clsname%Controller : public ApplicationController {
    Q_OBJECT
public slots:
    void index();
    void show(const QString &%id%);
    void create();
    void save(const QString &%id%);
    void remove(const QString &%id%);
};

)";


constexpr auto CONTROLLER_SOURCE_FILE_TEMPLATE = R"(
#include "%name%controller.h"
#include "%name%service.h"
#include <TreeFrogController>

static %clsname%Service service;


void %clsname%Controller::index()
{
    service.index();
    render();
}

void %clsname%Controller::show(const QString &%id%)
{
    service.show(%var1%);
    render();
}

void %clsname%Controller::create()
{
    %type% %id%;

    switch (request().method()) {
    case Tf::Get:
        render();
        break;
    case Tf::Post:
        %id% = service.create(request());
        if (%condition%) {
            redirect(urla("show", %id%));
        } else {
            render();
        }
        break;
    default:
        renderErrorResponse(Tf::NotFound);
        break;
    }
}

void %clsname%Controller::save(const QString &%id%)
{
    int res;

    switch (request().method()) {
    case Tf::Get:
        service.edit(session(), %var1%);
        render();
        break;
    case Tf::Post:
        res = service.save(request(), session(), %var1%);
        if (res > 0) {
            // Save completed
            redirect(urla("show", %id%));
        } else if (res < 0) {
            // Failed
            render();
        } else {
            // Retry
            redirect(urla("save", %id%));
        }
        break;
    default:
        renderErrorResponse(Tf::NotFound);
        break;
    }
}

void %clsname%Controller::remove(const QString &%id%)
{
    switch (request().method()) {
    case Tf::Post:
        service.remove(%var1%);
        redirect(urla("index"));
        break;
    default:
        renderErrorResponse(Tf::NotFound);
        break;
    }
}

// Don't remove below this line
T_DEFINE_CONTROLLER(%clsname%Controller)
)";


constexpr auto CONTROLLER_TINY_HEADER_FILE_TEMPLATE = R"(
#pragma once

#include "applicationcontroller.h"


class T_CONTROLLER_EXPORT %clsname%Controller : public ApplicationController
{
    Q_OBJECT
public:
    %clsname%Controller() : ApplicationController() { }

public slots:
%actions%};

)";


constexpr auto CONTROLLER_TINY_SOURCE_FILE_TEMPLATE = R"(
#include "%name%controller.h"


%actions%// Don't remove below this line
T_DEFINE_CONTROLLER(%clsname%Controller)
)";


const QMap<int, QString> convMethod = {
    {QMetaType::Int, "%1.toInt()"},
    {QMetaType::UInt, "%1.toUInt()"},
    {QMetaType::LongLong, "%1.toLongLong()"},
    {QMetaType::ULongLong, "%1.toULongLong()"},
    {QMetaType::Double, "%1.toDouble()"},
    {QMetaType::QByteArray, "%1.toByteArray()"},
    {QMetaType::QString, "%1"},
    {QMetaType::QDate, "QDate::fromString(%1)"},
    {QMetaType::QTime, "QTime::fromString(%1)"},
    {QMetaType::QDateTime, "QDateTime::fromString(%1)"},
};

const QMap<int, QString> conditionString = {
    {QMetaType::Int, "%1 > 0"},
    {QMetaType::UInt, "%1 > 0"},
    {QMetaType::LongLong, "%1 > 0"},
    {QMetaType::ULongLong, "%1 > 0"},
    {QMetaType::Double, "%1 > 0"},
    {QMetaType::QByteArray, "!%1.isEmpty()"},
    {QMetaType::QString, "!%1.isEmpty()"},
    {QMetaType::QDate, "!%1.isNull()"},
    {QMetaType::QTime, "!%1.isNull()"},
    {QMetaType::QDateTime, "!%1.isNull()"},
};

const QStringList ngCtlrName = {
    "layouts",
    "partial",
    "direct",
    "_src",
    "mailer",
};


ControllerGenerator::ControllerGenerator(const QString &controller, const QList<QPair<QString, QMetaType::Type>> &fields, int pkIdx, int lockRevIdx) :
    _controllerName(controller), _fieldList(fields), _primaryKeyIndex(pkIdx), _lockRevIndex(lockRevIdx)
{
}


ControllerGenerator::ControllerGenerator(const QString &controller, const QStringList &actions) :
    _controllerName(fieldNameToEnumName(controller)), _actionList(actions)
{
}


bool ControllerGenerator::generate(const QString &dstDir) const
{
    // Reserved word check
    if (ngCtlrName.contains(_tableName.toLower())) {
        qCritical("Reserved word error. Please use another word.  Controller name: %s", qUtf8Printable(_tableName));
        return false;
    }

    QDir dir(dstDir);
    QStringList files;
    FileWriter fwh(dir.filePath(_controllerName.toLower() + "controller.h"));
    FileWriter fws(dir.filePath(_controllerName.toLower() + "controller.cpp"));

    if (_actionList.isEmpty()) {
        if (_fieldList.isEmpty()) {
            qCritical("Incorrect parameters.");
            return false;
        }

        QPair<QString, QMetaType::Type> pair;
        if (_primaryKeyIndex >= 0)
            pair = _fieldList[_primaryKeyIndex];

        // Generates a controller source code
        QString sessInsertStr;
        QString sessGetStr;
        QString revStr;
        QString varName = enumNameToVariableName(_controllerName);

        if (_lockRevIndex >= 0) {
            sessInsertStr = QString("            session().insert(\"%1_lockRevision\", model.lockRevision());\n").arg(varName);
            sessGetStr = QString("        int rev = session().value(\"%1_lockRevision\").toInt();\n").arg(varName);
            revStr = QLatin1String(", rev");
        }

        PlaceholderList replaceList = {
            {"name", _controllerName.toLower()},
            {"clsname", _controllerName},
            {"varname", varName},
            {"var1", convMethod.value(pair.second).arg(fieldNameToVariableName(pair.first))},
            {"code1", sessInsertStr},
            {"code2", sessGetStr},
            {"type", QString::fromLatin1(QMetaType(pair.second).name())},
            {"rev", revStr},
            {"id", fieldNameToVariableName(pair.first)},
            {"condition", conditionString.value(pair.second).arg(fieldNameToVariableName(pair.first))},
        };

        // Generates a controller header file
        QString code = replaceholder(CONTROLLER_HEADER_FILE_TEMPLATE, replaceList);
        fwh.write(code, false);
        files << fwh.fileName();

        // Generates a controller source file
        code = replaceholder(CONTROLLER_SOURCE_FILE_TEMPLATE, replaceList);
        fws.write(code, false);
        files << fws.fileName();

    } else {
        // Generates a controller header file
        QString actions;
        for (QStringListIterator i(_actionList); i.hasNext();) {
            actions.append("    void ").append(i.next()).append("();\n");
        }

        QString code = replaceholder(CONTROLLER_TINY_HEADER_FILE_TEMPLATE, PlaceholderList {{"clsname", _controllerName}, {"actions", actions}});
        fwh.write(code, false);
        files << fwh.fileName();

        // Generates a controller source code
        QString actimpl;
        for (QStringListIterator i(_actionList); i.hasNext();) {
            actimpl.append("void ").append(_controllerName).append("Controller::").append(i.next()).append("()\n{\n    // write code\n}\n\n");
        }
        code = replaceholder(CONTROLLER_TINY_SOURCE_FILE_TEMPLATE, PlaceholderList {{"name", _controllerName.toLower()}, {"clsname", _controllerName}, {"actions", actimpl}});
        fws.write(code, false);
        files << fws.fileName();
    }

    // Generates a project file
    ProjectFileGenerator progen(dir.filePath("controllers.pro"));
    return progen.add(files);
}


QString ControllerGenerator::generateIdString(const QString &id, int type)
{
    return convMethod.value(type).arg(fieldNameToVariableName(id));
}
