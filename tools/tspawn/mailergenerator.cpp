/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "mailergenerator.h"
#include "filewriter.h"
#include "global.h"
#include "projectfilegenerator.h"
#include <QtCore>

constexpr auto MAILER_HEADER_FILE_TEMPLATE = R"(
#pragma once
#include <TActionMailer>


class %clsname%Mailer : public TActionMailer {
public:
    %clsname%Mailer() { }
%actions%};

)";


constexpr auto MAILER_SOURCE_FILE_TEMPLATE = R"(
#include "%name%mailer.h"


%actions%
)";


MailerGenerator::MailerGenerator(const QString &name, const QStringList &actions) :
    _actionList(actions)
{
    _mailerName = fieldNameToEnumName(name);
}


bool MailerGenerator::generate(const QString &dst) const
{
    if (_actionList.isEmpty()) {
        qCritical("Bad parameter: Action name empty");
        return false;
    }

    QDir dstDir(dst);
    QStringList files;
    FileWriter fwh(dstDir.filePath(_mailerName.toLower() + "mailer.h"));
    FileWriter fws(dstDir.filePath(_mailerName.toLower() + "mailer.cpp"));

    // Generates a mailer header file
    QString act;
    for (QStringListIterator i(_actionList); i.hasNext();) {
        act.append("    void ").append(i.next()).append("();\n");
    }

    QString code = replaceholder(MAILER_HEADER_FILE_TEMPLATE, PlaceholderList {{"clsname", _mailerName}, {"actions", act}});
    fwh.write(code, false);
    files << fwh.fileName();

    // Generates a mailer source code
    QString actimpl;
    for (QStringListIterator i(_actionList); i.hasNext();) {
        actimpl.append("void ").append(_mailerName).append("Mailer::").append(i.next()).append("()\n{\n    //\n    // write code\n    //\n\n    deliver(\"mail\");\n}\n\n");
    }
    code = replaceholder(MAILER_SOURCE_FILE_TEMPLATE, PlaceholderList {{"name", _mailerName.toLower()}, {"actions", actimpl}});
    fws.write(code, false);
    files << fws.fileName();

    // Updates a project file
    ProjectFileGenerator progen(dstDir.filePath("controllers.pro"));
    return progen.add(files);
}
