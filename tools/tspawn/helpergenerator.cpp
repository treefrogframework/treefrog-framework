/* Copyright (c) 2016-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "helpergenerator.h"
#include "filewriter.h"
#include "global.h"
#include "projectfilegenerator.h"

constexpr auto HELPER_HEADER_TEMPLATE = R"(
#pragma once
#include <TGlobal>
#include "applicationhelper.h"


class T_HELPER_EXPORT %clsname% : public ApplicationHelper {
public:
    %clsname%();
};

)";

constexpr auto HELPER_IMPL_TEMPLATE = R"(
#include "%name%.h"


%clsname%::%clsname%() : ApplicationHelper()
{ }
)";


HelperGenerator::HelperGenerator(const QString &n)
{
    _name = fieldNameToEnumName(n);
}


bool HelperGenerator::generate(const QString &dst) const
{
    // Writes each files
    QDir dstDir(dst);
    const PlaceholderList replaceList = {
        {"clsname", _name},
        {"name", _name.toLower()},
    };
    QString output = replaceholder(HELPER_HEADER_TEMPLATE, replaceList);
    FileWriter(dstDir.filePath(_name.toLower() + ".h")).write(output, false);

    output = replaceholder(HELPER_IMPL_TEMPLATE, replaceList);
    FileWriter(dstDir.filePath(_name.toLower() + ".cpp")).write(output, false);

    // Updates the project file
    ProjectFileGenerator progen(dstDir.filePath("helpers.pro"));
    QStringList files;
    files << _name.toLower() + ".h" << _name.toLower() + ".cpp";
    return progen.add(files);
}
