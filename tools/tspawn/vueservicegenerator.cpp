/* Copyright (c) 2010-2021, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "vueservicegenerator.h"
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
    auto items = %clsname%::getAllJson();
    texport(items);
}

void %clsname%Service::show(%arg%)
{
    auto item = %clsname%::get(%id%).toJsonObject();
    texport(item);
}

%type% %clsname%Service::create(THttpRequest &request)
{
    auto item = request.formItems("%varname%");
    auto model = %clsname%::create(item);

    if (model.isNull()) {
        QString error = "Failed to create.";
        texport(error);
        texport(item);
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
%code1%        auto item = model.toJsonObject();
        texport(item);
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

    auto item = request.formItems("%varname%");
    model.setProperties(item);
    if (!model.save()) {
        texport(item);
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


VueServiceGenerator::VueServiceGenerator(const QString &service, const QList<QPair<QString, QMetaType::Type>> &fields, int pkIdx, int lockRevIdx) :
    ServiceGenerator(service, fields, pkIdx, lockRevIdx)
{
}


QString VueServiceGenerator::headerFileTemplate() const
{
    return QLatin1String(SERVICE_HEADER_FILE_TEMPLATE);
}


QString VueServiceGenerator::sourceFileTemplate() const
{
    return QLatin1String(SERVICE_SOURCE_FILE_TEMPLATE);
}
