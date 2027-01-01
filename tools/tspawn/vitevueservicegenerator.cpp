/* Copyright (c) 2010-2021, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "vitevueservicegenerator.h"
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
    QJsonObject props {
        {"items", %clsname%::getAllJson()}
    };
    texport(props);
}

void %clsname%Service::show(%arg%)
{
    auto model = %clsname%::get(%id%);
    QJsonObject props {
        {"item", model.toJsonObject()},
        {"error", QString()},
        {"notice", Tf::currentController()->flashVariant("notice").toString()},
    };

    if (model.isNull()) {
        props["error"] = "Data not found.";
    }
    texport(props);
}

%type% %clsname%Service::create(THttpRequest &request)
{
    auto item = request.formItems("%varname%");
    auto model = %clsname%::create(item);

    if (model.isNull()) {
        QJsonObject props {
            {"item", QJsonObject::fromVariantMap(item)},
            {"error", "Failed to create."},
        };
        texport(props);
        return %erres%;  // render
    }

    QString notice = "Created successfully.";
    tflash(notice);
    return model.%id%();  // redirect to show
}

void %clsname%Service::edit(TSession& session, %arg%)
{
    QJsonObject props {
        {"item", QJsonObject()},
        {"error", Tf::currentController()->flashVariant("error").toString()},
    };

    auto model = %clsname%::get(%id%);
    if (!model.isNull()) {
        props["item"] = model.toJsonObject();
%code1%    }
    texport(props);  // render
}

int %clsname%Service::save(THttpRequest &request, TSession &session, %arg%)
{
%code2%    auto model = %clsname%::get(%id%%rev%);

    if (model.isNull()) {
        QString error = "Original data not found. It may have been updated/removed by another transaction.";
        tflash(error);
        return 0;  // redirect to save
    }

    auto item = request.formItems("%varname%");
    model.setProperties(item);
    if (!model.save()) {
        QJsonObject props {
            {"item", QJsonObject::fromVariantMap(item)},
            {"error", QString("Failed to update.")},
        };
        texport(props);
        return -1;  // render
    }

    QString notice = "Updated successfully.";
    tflash(notice);
    return 1;  // redirect to show
}

bool %clsname%Service::remove(%arg%)
{
    auto %varname% = %clsname%::get(%id%);
    return %varname%.remove();
}

)";


ViteVueServiceGenerator::ViteVueServiceGenerator(const QString &service, const QList<QPair<QString, QMetaType::Type>> &fields, int pkIdx, int lockRevIdx) :
    ServiceGenerator(service, fields, pkIdx, lockRevIdx)
{
}


QString ViteVueServiceGenerator::headerFileTemplate() const
{
    return QLatin1String(SERVICE_HEADER_FILE_TEMPLATE);
}


QString ViteVueServiceGenerator::sourceFileTemplate() const
{
    return QLatin1String(SERVICE_SOURCE_FILE_TEMPLATE);
}
