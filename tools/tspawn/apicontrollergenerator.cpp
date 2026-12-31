/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "apicontrollergenerator.h"
#include "controllergenerator.h"
#include "filewriter.h"
#include "global.h"
#include "modelgenerator.h"
#include "projectfilegenerator.h"
#include "tableschema.h"
#include <QtCore>

constexpr auto ROUTES_FILE = "config/routes.cfg";

constexpr auto CONTROLLER_HEADER_FILE_TEMPLATE = R"(#pragma once
#include "applicationcontroller.h"


// This API has no authentication; anyone who can access the server can change
// the data. Check the user in preFilter() before you publish it; see the example
// in the source file.
class T_CONTROLLER_EXPORT Api%clsname%Controller : public ApplicationController {
    Q_OBJECT
public:
    // The API uses neither the session nor the cookie. To call it from the pages
    // of logged-in users, remove both of these functions.
    bool sessionEnabled() const override { return false; }
    bool csrfProtectionEnabled() const override { return false; }

public slots:
    void index();
    void search();
    void get(const QString &%id%);
    void create();
    void save(const QString &%id%);
    void remove(const QString &%id%);

private:
    void renderResponse(Tf::StatusCode status, const QJsonObject &json);
    void renderMethodNotAllowed(const QByteArray &allow);
};

)";


constexpr auto CONTROLLER_SOURCE_FILE_TEMPLATE = R"(#include "api%name%controller.h"
#include "api%name%service.h"

static Api%clsname%Service service;

/*
// Example of the authentication with a Bearer token. findUser() is a function of
// your application that verifies the token. Declare preFilter() in the header too:
//   bool preFilter() override;
bool Api%clsname%Controller::preFilter()
{
    const auto user = findUser(request().bearerToken());
    if (user.isNull()) {
        renderUnauthorized();
        return false;
    }
    return true;
}
*/

void Api%clsname%Controller::index()
{
    auto [status, json] = service.index(request());
    renderResponse(status, json);
}

void Api%clsname%Controller::search()
{
    if (request().method() != Tf::HttpMethod::Query) {
        renderMethodNotAllowed("QUERY");
        return;
    }

    auto [status, json] = service.search(request());
    renderResponse(status, json);
}

void Api%clsname%Controller::get(const QString &%id%)
{
    auto [status, json] = service.get(%var1%);
    renderResponse(status, json);
}

void Api%clsname%Controller::create()
{
    if (request().method() != Tf::HttpMethod::Post) {
        renderMethodNotAllowed("POST");
        return;
    }

    auto [status, json] = service.create(request());
    if (status == Tf::StatusCode::Created) {
        const QString %id% = json["data"].toObject()["%id%"].toVariant().toString();
        httpResponse().header().setRawHeader("Location", urla("get", %id%).toEncoded());
    }
    renderResponse(status, json);
}

void Api%clsname%Controller::save(const QString &%id%)
{
    switch (request().method()) {
    case Tf::HttpMethod::Put:
    case Tf::HttpMethod::Patch:
    case Tf::HttpMethod::Post: {
        auto [status, json] = service.save(request(), %var1%);
        renderResponse(status, json);
        break;
    }
    default:
        renderMethodNotAllowed("PUT, PATCH, POST");
        break;
    }
}

void Api%clsname%Controller::remove(const QString &%id%)
{
    switch (request().method()) {
    case Tf::HttpMethod::Delete:
    case Tf::HttpMethod::Post: {
        auto [status, json] = service.remove(%var1%);
        renderResponse(status, json);
        break;
    }
    default:
        renderMethodNotAllowed("DELETE, POST");
        break;
    }
}

void Api%clsname%Controller::renderResponse(Tf::StatusCode status, const QJsonObject &json)
{
    setStatusCode(status);
    if (status == Tf::StatusCode::NoContent) {
        renderText("");
    } else if ((int)status >= 400) {
        sendData(QJsonDocument(json).toJson(QJsonDocument::Compact), "application/problem+json");  // RFC 9457
    } else {
        renderJson(json);
    }
}

void Api%clsname%Controller::renderMethodNotAllowed(const QByteArray &allow)
{
    httpResponse().header().setRawHeader("Allow", allow);
    renderResponse(Tf::StatusCode::MethodNotAllowed, {
        {"type", "about:blank"},
        {"title", "Method Not Allowed"},
        {"status", (int)Tf::StatusCode::MethodNotAllowed},
    });
}

// Don't remove below this line
T_DEFINE_CONTROLLER(Api%clsname%Controller)
)";


const QStringList ngCtlrName = {
    "layouts",
    "partial",
    "direct",
    "_src",
    "mailer",
};


ApiControllerGenerator::ApiControllerGenerator(const QString &controller, const QList<QPair<QString, QMetaType::Type>> &fields, int pkIdx) :
    _controllerName(controller), _fieldList(fields), _pkIndex(pkIdx)
{
}


bool ApiControllerGenerator::generate(const QString &dstDir) const
{
    // Reserved word check
    if (ngCtlrName.contains(_tableName.toLower())) {
        qCritical("Reserved word error. Please use another word.  Controller name: %s", qPrintable(_tableName));
        return false;
    }

    QDir dir(dstDir);
    QStringList files;
    FileWriter fwh(dir.filePath(QLatin1String("api") + _controllerName.toLower() + "controller.h"));
    FileWriter fws(dir.filePath(QLatin1String("api") + _controllerName.toLower() + "controller.cpp"));

    if (_fieldList.isEmpty()) {
        qCritical("Incorrect parameters.");
        return false;
    }

    QPair<QString, QMetaType::Type> pair;
    if (_pkIndex >= 0) {
        pair = _fieldList[_pkIndex];
    } else {
        return false;
    }

    PlaceholderList replaceList = {
        {"name", _controllerName.toLower()},
        {"clsname", _controllerName},
        {"var1", ControllerGenerator::generateIdString(pair.first, pair.second)},
        {"arg", ModelGenerator::createParam(pair.second, pair.first)},
        {"id", fieldNameToVariableName(pair.first)},
    };

    // Generates a API controller header file
    QString code = replaceholder(CONTROLLER_HEADER_FILE_TEMPLATE, replaceList);
    fwh.write(code, false);
    files << fwh.fileName();

    // Generates a API controller source file
    code = replaceholder(CONTROLLER_SOURCE_FILE_TEMPLATE, replaceList);
    fws.write(code, false);
    files << fws.fileName();

    // Generates a project file
    ProjectFileGenerator progen(dir.filePath("controllers.pro"));
    return progen.add(files);
}


// Routes of the API, in the format of routes.cfg
static QStringList apiRoutes(const QString &name)
{
    const QString path = "/api/" + name.toLower();
    const QString ctrl = "Api" + name;

    return {
        "get     " + path + "         " + ctrl + ".index",
        "query   " + path + "         " + ctrl + ".search",
        "post    " + path + "         " + ctrl + ".create",
        "get     " + path + "/:param  " + ctrl + ".get",
        "put     " + path + "/:param  " + ctrl + ".save",
        "patch   " + path + "/:param  " + ctrl + ".save",
        "delete  " + path + "/:param  " + ctrl + ".remove",
    };
}


// Returns the items of the line, that is the method, the path and the action
static QStringList routeItems(const QByteArray &line)
{
    return QString::fromUtf8(line).simplified().toLower().split(' ');
}


bool ApiControllerGenerator::addRoutes() const
{
    QFile file(ROUTES_FILE);
    if (!file.open(QIODevice::ReadOnly)) {
        qCritical("failed to open file: %s", ROUTES_FILE);
        return false;
    }
    QByteArray text = file.readAll();
    file.close();

    const QByteArray eol = text.contains("\r\n") ? "\r\n" : "\n";
    QByteArray routes;

    for (auto &route : apiRoutes(_controllerName)) {
        bool exists = false;
        const auto items = routeItems(route.toUtf8());
        for (auto &line : text.split('\n')) {
            // Doesn't add another action for the same method and path
            exists |= (routeItems(line).mid(0, 2) == items.mid(0, 2));
        }
        if (!exists) {
            routes += route.toUtf8() + eol;
        }
    }

    if (routes.isEmpty()) {
        std::printf("  unchanged %s\n", ROUTES_FILE);
        return true;
    }

    if (!text.isEmpty() && !text.endsWith('\n')) {
        text += eol;
    }
    text += eol + routes;

    if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.length()) {
        qCritical("failed to write file: %s", ROUTES_FILE);
        return false;
    }
    std::printf("  updated   %s\n", ROUTES_FILE);
    return true;
}


bool ApiControllerGenerator::removeRoutes(const QString &name)
{
    QFile file(ROUTES_FILE);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray text = file.readAll();
    file.close();

    QList<QStringList> routes;
    for (auto &route : apiRoutes(name)) {
        routes << routeItems(route.toUtf8());
    }

    QByteArrayList lines;
    bool removed = false;
    for (auto &line : text.split('\n')) {
        if (routes.contains(routeItems(line))) {
            if (!removed && !lines.isEmpty() && lines.last().trimmed().isEmpty()) {
                lines.removeLast();  // the blank line that addRoutes() wrote
            }
            removed = true;
        } else {
            lines << line;
        }
    }
    if (!removed) {
        return true;
    }

    const QByteArray data = lines.join('\n');
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.length()) {
        qCritical("failed to write file: %s", ROUTES_FILE);
        return false;
    }
    std::printf("  updated   %s\n", ROUTES_FILE);
    return true;
}
