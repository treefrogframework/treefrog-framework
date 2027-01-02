/* Copyright (c) 2015-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "websocketgenerator.h"
#include "filewriter.h"
#include "global.h"
#include "projectfilegenerator.h"

constexpr auto ENDPOINT_HEADER_TEMPLATE = R"(
#pragma once
#include "applicationendpoint.h"


class T_CONTROLLER_EXPORT %clsname%Endpoint : public ApplicationEndpoint {
    Q_OBJECT
public:
    %clsname%Endpoint();
    %clsname%Endpoint(const %clsname%Endpoint &other);

protected:
    bool onOpen(const TSession &httpSession) override;
    void onClose(int closeCode) override;
    void onTextReceived(const QString &text) override;
    void onBinaryReceived(const QByteArray &binary) override;
};

)";

constexpr auto ENDPOINT_IMPL_TEMPLATE = R"(
#include "%name%endpoint.h"


%clsname%Endpoint::%clsname%Endpoint() :
    ApplicationEndpoint()
{ }

%clsname%Endpoint::%clsname%Endpoint(const %clsname%Endpoint &) :
    ApplicationEndpoint()
{ }

bool %clsname%Endpoint::onOpen(const TSession &)
{
    return true;
}

void %clsname%Endpoint::onClose(int)
{ }

void %clsname%Endpoint::onTextReceived(const QString &)
{
    // write code
}

void %clsname%Endpoint::onBinaryReceived(const QByteArray &)
{ }


// Don't remove below this line
T_DEFINE_CONTROLLER(%clsname%Endpoint)
)";


WebSocketGenerator::WebSocketGenerator(const QString &n)
{
    _name = fieldNameToEnumName(n);
    _name.remove(QRegularExpression("endpoint$", QRegularExpression::CaseInsensitiveOption));
}


bool WebSocketGenerator::generate(const QString &dst) const
{
    // Writes each files
    QDir dstDir(dst);
    const PlaceholderList replaceList = {
        {"clsname", _name},
        {"name", _name.toLower()},
    };
    QString output = replaceholder(ENDPOINT_HEADER_TEMPLATE, replaceList);
    FileWriter(dstDir.filePath(_name.toLower() + "endpoint.h")).write(output, false);

    output = replaceholder(ENDPOINT_IMPL_TEMPLATE, replaceList);
    FileWriter(dstDir.filePath(_name.toLower() + "endpoint.cpp")).write(output, false);

    // Updates the project file
    ProjectFileGenerator progen(dstDir.filePath("controllers.pro"));
    QStringList files;
    files << _name.toLower() + "endpoint.h" << _name.toLower() + "endpoint.cpp";
    return progen.add(files);
}
