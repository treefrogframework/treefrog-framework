/* Copyright (c) 2010-2021, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "apiservicegenerator.h"
#include "filewriter.h"
#include "global.h"
#include "projectfilegenerator.h"
#include "modelgenerator.h"
#include "tableschema.h"
#include <tfnamespace.h>
#include <QtCore>


constexpr auto SERVICE_HEADER_FILE_TEMPLATE = R"(
#pragma once
#include <QJsonObject>
#include <TGlobal>
#include <utility>

class THttpRequest;


class T_MODEL_EXPORT Api%clsname%Service {
public:
    using Response = std::pair<Tf::StatusCode, QJsonObject>;

    Response index(const THttpRequest &request);
    Response search(const THttpRequest &request);
    Response get(%arg%);
    Response create(const THttpRequest &request);
    Response save(const THttpRequest &request, %arg%);
    Response remove(%arg%);
};

)";


constexpr auto SERVICE_SOURCE_FILE_TEMPLATE = R"(
#include "api%name%service.h"
#include "objects/%name%.h"
#include "sqlobjects/%name%object.h"
#include <TreeFrogModel>
#include <THttpRequest>
#include <THttpUtility>
%include%#include <algorithm>

constexpr int DEFAULT_LIMIT = 50;
constexpr int MAX_LIMIT = 100;

// Properties that clients can set. The others in a request are ignored.
static const QStringList writableProperties = {
%writable%};


// Problem details (RFC 9457). The errors are the messages of the properties.
static Api%clsname%Service::Response error(Tf::StatusCode status, const QString &detail, const QList<QPair<QString, QString>> &errors = {})
{
    QJsonObject problem {
        {"type", "about:blank"},
        {"title", QString::fromLatin1(THttpUtility::getResponseReasonPhrase(status))},
        {"status", (int)status},
        {"detail", detail},
    };
    if (!errors.isEmpty()) {
        QJsonArray array;
        for (auto &[name, message] : errors) {
            array.append(QJsonObject {{"pointer", "#/" + name}, {"detail", message}});
        }
        problem.insert("errors", array);
    }
    return {status, problem};
}


static QVariantMap writableValues(const QJsonObject &json)
{
    QVariantMap values;
    for (auto &name : writableProperties) {
        if (json.contains(name)) {
            values.insert(name, json.value(name).toVariant());
        }
    }
    return values;
}


// GET ?page=1&limit=50
Api%clsname%Service::Response Api%clsname%Service::index(const THttpRequest &request)
{
    const int page = std::clamp(request.queryItemValue("page").toInt(), 1, 1000000);
    int limit = request.queryItemValue("limit").toInt();
    limit = (limit > 0) ? std::min(limit, MAX_LIMIT) : DEFAULT_LIMIT;
    const auto list = tfGetModelListByCriteria<%clsname%, %clsname%Object>(TCriteria(), %clsname%Object::%idenum%, Tf::AscendingOrder, limit, (page - 1) * limit);

    QJsonObject json {
        {"data", tfConvertToJsonArray(list)},
        {"total", %clsname%::count()},
        {"page", page},
        {"limit", limit},
    };
    return {Tf::StatusCode::OK, json};
}


// QUERY
Api%clsname%Service::Response Api%clsname%Service::search(const THttpRequest &request)
{
    if (request.jsonData().isNull()) {
        return error(Tf::StatusCode::BadRequest, "The body must be JSON");
    }

    // Decide the format of the conditions, and add them in request.jsonData() to the criteria here.
    // If they can't be processed, return Tf::StatusCode::UnprocessableContent.
    TCriteria criteria;

    const auto list = tfGetModelListByCriteria<%clsname%, %clsname%Object>(criteria, %clsname%Object::%idenum%, Tf::AscendingOrder, DEFAULT_LIMIT);
    return {Tf::StatusCode::OK, {{"data", tfConvertToJsonArray(list)}}};
}


Api%clsname%Service::Response Api%clsname%Service::get(%arg%)
{
    const auto model = %clsname%::get(%id%);
    if (model.isNull()) {
        return error(Tf::StatusCode::NotFound, "There is no such item");
    }
    return {Tf::StatusCode::OK, {{"data", model.toJsonObject()}}};
}


Api%clsname%Service::Response Api%clsname%Service::create(const THttpRequest &request)
{
    if (!request.jsonData().isObject()) {
        return error(Tf::StatusCode::BadRequest, "The body must be a JSON object");
    }

    const QJsonObject json = request.jsonData().object();
%valuesdecl% values = writableValues(json);
%createpk%
    // Validate the values here. If they are invalid, return the messages:
    //   return error(Tf::StatusCode::UnprocessableContent, "Invalid values", {{"name", "message"}});

    const auto model = %clsname%::create(values);
    if (model.isNull()) {
        return error(Tf::StatusCode::InternalServerError, "Failed to create");
    }
    return {Tf::StatusCode::Created, {{"data", model.toJsonObject()}}};
}


Api%clsname%Service::Response Api%clsname%Service::save(const THttpRequest &request, %arg%)
{
    if (!request.jsonData().isObject()) {
        return error(Tf::StatusCode::BadRequest, "The body must be a JSON object");
    }

    auto model = %clsname%::get(%id%);
    if (model.isNull()) {
        return error(Tf::StatusCode::NotFound, "There is no such item");
    }

    const QJsonObject json = request.jsonData().object();
%checklock%    const QVariantMap values = writableValues(json);

    // Validate the values here. If they are invalid, return the messages:
    //   return error(Tf::StatusCode::UnprocessableContent, "Invalid values", {{"name", "message"}});

    // The properties that aren't in the request are not changed
    model.setProperties(values);
%update%    return {Tf::StatusCode::OK, {{"data", model.toJsonObject()}}};
}


Api%clsname%Service::Response Api%clsname%Service::remove(%arg%)
{
    auto model = %clsname%::get(%id%);
    if (model.isNull()) {
        return error(Tf::StatusCode::NotFound, "There is no such item");
    }

%remove%    return {Tf::StatusCode::NoContent, {}};
}
)";


constexpr auto CREATE_PRIMARY_KEY_TEMPLATE = R"(
    // The primary key isn't generated by the database
    const QVariant key = json.value("%id%").toVariant();
    if (key.toString().isEmpty()) {
        return error(Tf::StatusCode::UnprocessableContent, "Invalid values", {{"%id%", "Required"}});
    }
    if (!%clsname%::get(key.value<%idtype%>()).isNull()) {
        return error(Tf::StatusCode::Conflict, "Already exists");
    }
    values.insert("%id%", key);
)";

constexpr auto CHECK_LOCK_TEMPLATE = R"(    if (json.contains("%lockrev%") && json.value("%lockrev%").toInt() != model.%lockrev%()) {
        return error(Tf::StatusCode::Conflict, "Updated by another request");
    }

)";

constexpr auto EXECUTE_TEMPLATE = R"(    if (!model.%function%()) {
        return error(Tf::StatusCode::InternalServerError, "Failed to %function%");
    }
)";

constexpr auto EXECUTE_WITH_LOCK_TEMPLATE = R"(    try {
        if (!model.%function%()) {
            return error(Tf::StatusCode::InternalServerError, "Failed to %function%");
        }
    } catch (const SqlException &) {  // The lock revision has been changed
        return error(Tf::StatusCode::Conflict, "Updated by another request");
    }
)";

// Properties that are set by the framework
const QStringList excludedProperties = {
    "createdAt",
    "updatedAt",
    "modifiedAt",
    "lockRevision",
};


ApiServiceGenerator::ApiServiceGenerator(const QString &service, const QList<QPair<QString, QMetaType::Type>> &fields, int pkIdx, int autoValIdx, int lockRevIdx) :
    _serviceName(service), _fieldList(fields), _pkIndex(pkIdx), _autoValueIndex(autoValIdx), _lockRevIndex(lockRevIdx)
{
}


bool ApiServiceGenerator::generate(const QString &dstDir) const
{
    QDir dir(dstDir);
    QStringList files;
    FileWriter fwh(dir.filePath(QLatin1String("api") + _serviceName.toLower() + "service.h"));
    FileWriter fws(dir.filePath(QLatin1String("api") +_serviceName.toLower() + "service.cpp"));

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

    QString writable;
    for (int i = 0; i < _fieldList.count(); ++i) {
        const QString name = fieldNameToVariableName(_fieldList[i].first);
        if (i != _pkIndex && i != _autoValueIndex && !excludedProperties.contains(name, Qt::CaseInsensitive)) {
            writable += "    \"" + name + "\",\n";
        }
    }

    const PlaceholderList baseList = {
        {"name", _serviceName.toLower()},
        {"clsname", _serviceName},
        {"arg", ModelGenerator::createParam(pair.second, pair.first)},
        {"id", fieldNameToVariableName(pair.first)},
        {"idenum", fieldNameToEnumName(pair.first)},
        {"idtype", QString::fromLatin1(QMetaType(pair.second).name())},
        {"lockrev", (_lockRevIndex >= 0) ? fieldNameToVariableName(_fieldList[_lockRevIndex].first) : QString()},
    };
    const bool lock = (_lockRevIndex >= 0);
    const bool keyRequired = (_pkIndex != _autoValueIndex);
    const QString execute = lock ? EXECUTE_WITH_LOCK_TEMPLATE : EXECUTE_TEMPLATE;

    const PlaceholderList replaceList = baseList + PlaceholderList {
        {"include", lock ? "#include <TfException>\n" : ""},
        {"writable", writable},
        {"valuesdecl", keyRequired ? "    QVariantMap" : "    const QVariantMap"},
        {"createpk", keyRequired ? replaceholder(CREATE_PRIMARY_KEY_TEMPLATE, baseList) : QString()},
        {"checklock", lock ? replaceholder(CHECK_LOCK_TEMPLATE, baseList) : QString()},
        {"update", replaceholder(execute, {{"function", "update"}})},
        {"remove", replaceholder(execute, {{"function", "remove"}})},
    };

    // Generates a service header file
    QString code = replaceholder(SERVICE_HEADER_FILE_TEMPLATE, replaceList);
    fwh.write(code, false);
    files << fwh.fileName();

    // Generates a controller source code
    code = replaceholder(SERVICE_SOURCE_FILE_TEMPLATE, replaceList);
    fws.write(code, false);
    files << fws.fileName();

    // Generates a project file
    ProjectFileGenerator progen(dir.filePath("models.pro"));
    return progen.add(files);
}
