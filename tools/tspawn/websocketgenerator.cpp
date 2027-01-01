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


class T_CONTROLLER_EXPORT %1Endpoint : public ApplicationEndpoint {
    Q_OBJECT
public:
    %1Endpoint();
    %1Endpoint(const %1Endpoint &other);

protected:
    bool onOpen(const TSession &httpSession) override;
    void onClose(int closeCode) override;
    void onTextReceived(const QString &text) override;
    void onBinaryReceived(const QByteArray &binary) override;
};

)";

constexpr auto ENDPOINT_IMPL_TEMPLATE = R"(
#include "%1endpoint.h"


%2Endpoint::%2Endpoint() :
    ApplicationEndpoint()
{ }

%2Endpoint::%2Endpoint(const %2Endpoint &) :
    ApplicationEndpoint()
{ }

bool %2Endpoint::onOpen(const TSession &)
{
    return true;
}

void %2Endpoint::onClose(int)
{ }

void %2Endpoint::onTextReceived(const QString &)
{
    // write code
}

void %2Endpoint::onBinaryReceived(const QByteArray &)
{ }


// Don't remove below this line
T_DEFINE_CONTROLLER(%2Endpoint)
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
    QString output = QString(ENDPOINT_HEADER_TEMPLATE).arg(_name);
    FileWriter(dstDir.filePath(_name.toLower() + "endpoint.h")).write(output, false);

    output = QString(ENDPOINT_IMPL_TEMPLATE).arg(_name.toLower()).arg(_name);
    FileWriter(dstDir.filePath(_name.toLower() + "endpoint.cpp")).write(output, false);

    // Updates the project file
    ProjectFileGenerator progen(dstDir.filePath("controllers.pro"));
    QStringList files;
    files << _name.toLower() + "endpoint.h" << _name.toLower() + "endpoint.cpp";
    return progen.add(files);
}
