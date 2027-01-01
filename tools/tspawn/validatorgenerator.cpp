/* Copyright (c) 2011-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "validatorgenerator.h"
#include "filewriter.h"
#include "global.h"
#include "projectfilegenerator.h"

constexpr auto VALIDATOR_HEADER_TEMPLATE = R"(
#pragma once
#include <TGlobal>
#include <TFormValidator>


class T_HELPER_EXPORT %1Validator : public TFormValidator {
public:
    %1Validator();
};

Q_DECLARE_METATYPE(%1Validator)

)";

constexpr auto VALIDATOR_IMPL_TEMPLATE = R"(
#include "%1validator.h"


%2Validator::%2Validator() : TFormValidator()
{
    //Set the rules below
    //setRule("xxxx", Tf::ValidationRule::MaxLength, 20);
    //  :
}
)";


ValidatorGenerator::ValidatorGenerator(const QString &validator)
{
    _name = fieldNameToEnumName(validator);
    _name.remove(QRegularExpression("validator$", QRegularExpression::CaseInsensitiveOption));
}


bool ValidatorGenerator::generate(const QString &dst) const
{
    // Writes each files
    QDir dstDir(dst);
    QString output = QString(VALIDATOR_HEADER_TEMPLATE).arg(_name);
    FileWriter(dstDir.filePath(_name.toLower() + "validator.h")).write(output, false);

    output = QString(VALIDATOR_IMPL_TEMPLATE).arg(_name.toLower()).arg(_name);
    FileWriter(dstDir.filePath(_name.toLower() + "validator.cpp")).write(output, false);

    // Updates the project file
    ProjectFileGenerator progen(dstDir.filePath("helpers.pro"));
    QStringList files;
    files << _name.toLower() + "validator.h" << _name.toLower() + "validator.cpp";
    return progen.add(files);
}
