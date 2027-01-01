/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "otamagenerator.h"
#include "filewriter.h"
#include "global.h"
#include "projectfilegenerator.h"
#include "util.h"

constexpr auto INDEX_HTML_TEMPLATE = R"(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <title data-tf="@head_title"></title>
</head>
<body>

<h1>Listing %1</h1>

<a href="#" data-tf="@link_to_entry">Create a new %1</a><br />
<br />
<table border="1" cellpadding="5" style="border: 1px #d0d0d0 solid; border-collapse: collapse;">
  <tr>
%2    <th></th>
  </tr>
  <tr data-tf="@for">
%3    <td>
      <a href="#" data-tf="@link_to_show">Show</a>
      <a href="#" data-tf="@link_to_edit">Edit</a>
      <a href="#" data-tf="@link_to_remove">Remove</a>
    </td>
  </tr>
</table>

</body>
</html>
)";

constexpr auto INDEX_OTM_TEMPLATE = R"~(
#include "objects/%1.h"

@head_title ~= controller()->name() + ": " + controller()->activeAction()

@for :
tfetch(QList<%2>, %3List);
for (const auto &i : %3List) {
    %%
}

%4@link_to_entry :== linkTo("Create a new %6", urla("create"))

@link_to_show :== linkTo("Show", urla("show", i.%5()))

@link_to_edit :== linkTo("Edit", urla("save", i.%5()))

@link_to_remove :== linkTo("Remove", urla("remove", i.%5()), Tf::Post, "confirm('Are you sure?')")
)~";

constexpr auto SHOW_HTML_TEMPLATE = R"(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <title data-tf="@head_title"></title>
</head>
<body>
<p style="color: red" data-tf="@error_msg"></p>
<p style="color: green" data-tf="@notice_msg"></p>

<h1>Showing %1</h1>
%2
<a href="#" data-tf="@link_to_edit">Edit</a> |
<a href="#" data-tf="@link_to_index">Back</a>

</body>
</html>
)";

constexpr auto SHOW_OTM_TEMPLATE = R"(
#include "objects/%1.h"

#init
 tfetch(%2, %3);

@head_title ~= controller()->name() + ": " + controller()->activeAction()

@error_msg ~=$ error

@notice_msg ~=$ notice

%4@link_to_edit :== linkTo("Edit", urla("save", %3.%5()))

@link_to_index :== linkTo("Back", urla("index"))
)";

constexpr auto CREATE_HTML_TEMPLATE = R"(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <title data-tf="@head_title"></title>
</head>
<body>
<p style="color: red" data-tf="@error_msg"></p>
<p style="color: green" data-tf="@notice_msg"></p>

<h1>New %1</h1>

<form method="post" data-tf="@entry_form">
%2  <p>
    <input type="submit" value="Create" />
  </p>
</form>

<a href="#" data-tf="@link_to_index">Back</a>

</body>
</html>
)";

constexpr auto CREATE_OTM_TEMPLATE = R"(
#include "objects/%1.h"

#init
 tfetch(QVariantMap, %2);

@head_title ~= controller()->name() + ": " + controller()->activeAction()

@error_msg ~=$ error

@notice_msg ~=$ notice

@entry_form |== formTag(urla("create"))

%3@link_to_index |== linkTo("Back", urla("index"))
)";

constexpr auto SAVE_HTML_TEMPLATE = R"(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <title data-tf="@head_title"></title>
</head>
<body>
<p style="color: red" data-tf="@error_msg"></p>
<p style="color: green" data-tf="@notice_msg"></p>

<h1>Editing %1</h1>

<form method="post" data-tf="@edit_form">
%2  <p>
    <input type="submit" value="Save" />
  </p>
</form>

<a href="#" data-tf="@link_to_show">Show</a> |
<a href="#" data-tf="@link_to_index">Back</a>

</body>
</html>
)";

constexpr auto SAVE_OTM_TEMPLATE = R"(
#include "objects/%1.h"

#init
 tfetch(QVariantMap, %2);

@head_title ~= controller()->name() + ": " + controller()->activeAction()

@error_msg ~=$ error

@notice_msg ~=$ notice

@edit_form |== formTag(urla("save", %2["%3"]))

%5@link_to_show |== linkTo("Show", urla("show", %2["%3"]))

@link_to_index |== linkTo("Back", urla("index"))
)";


static const QStringList excludedColumn = {
    "created_at",
    "updated_at",
    "modified_at",
    "lock_revision",
    "createdAt",
    "updatedAt",
    "modifiedAt",
    "lockRevision",
};


static const QStringList excludedDirName = {
    "layouts",
    "partial",
    "direct",
    "_src",
    "mailer",
};


OtamaGenerator::OtamaGenerator(const QString &view, const QList<QPair<QString, QMetaType::Type>> &fields, int pkIdx, int autoValIdx) :
    _viewName(view), _fieldList(fields), _primaryKeyIndex(pkIdx), _autoValueIndex(autoValIdx)
{
}


bool OtamaGenerator::generate(const QString &dstDir) const
{
    QDir dir(dstDir + _viewName.toLower());

    // Reserved word check
    if (excludedDirName.contains(dir.dirName())) {
        qCritical("Reserved word error. Please use another word.  View name: %s", qUtf8Printable(dir.dirName()));
        return false;
    }

    mkpath(dir);
    copy(dataDirPath + ".trim_mode", dir);

    // Generates view files
    generateViews(dir.path());
    return true;
}


QStringList OtamaGenerator::generateViews(const QString &dstDir) const
{
    QStringList files;

    if (_primaryKeyIndex < 0) {
        qWarning("Primary key not found. [view name: %s]", qUtf8Printable(_viewName));
        return files;
    }

    QDir dir(dstDir);
    FileWriter fw;
    QString output;
    QString caption = enumNameToCaption(_viewName);
    QString varName = enumNameToVariableName(_viewName);
    const QPair<QString, QMetaType::Type> &pkFld = _fieldList[_primaryKeyIndex];

    // Generates index.html
    QString th, td, indexOtm, showColumn, showOtm, entryColumn, editColumn, entryOtm, editOtm;
    for (int i = 0; i < _fieldList.count(); ++i) {
        const QPair<QString, QMetaType::Type> &p = _fieldList[i];
        QString cap = fieldNameToCaption(p.first);
        QString var = fieldNameToVariableName(p.first);
        QString mrk = p.first.toLower();
        QString readonly;

        if (!excludedColumn.contains(var, Qt::CaseInsensitive)) {
            th += "    <th>";
            th += cap;
            th += "</th>\n";

            td += "    <td data-tf=\"@";
            td += mrk;
            td += "\"></td>\n";

            indexOtm += QString("@%1 ~= i.%2()\n\n").arg(mrk, var);

            if (i != _autoValueIndex) {  // case of not auto-value field
                entryColumn += QString("  <p>\n    <label>%1<br /><input data-tf=\"@%2\" /></label>\n  </p>\n").arg(cap, mrk);
                entryOtm += QString("@%1 |== inputTextTag(\"%2[%3]\", %2[\"%3\"].toString())\n\n").arg(mrk, varName, var);
            }

            editColumn += QString("  <p>\n    <label>%1<br /><input data-tf=\"@%2\" /></label>\n  </p>\n").arg(cap, mrk);
            if (p.first == pkFld.first) {
                readonly = QLatin1String(", a(\"readonly\", \"readonly\")");
            }
            editOtm += QString("@%1 |== inputTextTag(\"%2[%3]\", %2[\"%3\"].toString()%4);\n\n").arg(mrk, varName, var, readonly);
        }
        showColumn += QString("<dt>%1</dt><dd data-tf=\"@%2\">(%3)</dd><br />\n").arg(cap, mrk, var);
        showOtm += QString("@%1 ~= %2.%3()\n\n").arg(mrk, varName, var);
    }

    output = QString(INDEX_HTML_TEMPLATE).arg(caption, th, td);
    fw.setFilePath(dir.filePath("index.html"));
    if (fw.write(output, false)) {
        files << fw.fileName();
    }

    // Generates index.otm
    QString pkVarName = fieldNameToVariableName(pkFld.first);
    output = QString(INDEX_OTM_TEMPLATE).arg(varName.toLower(), _viewName, varName, indexOtm, pkVarName, caption);
    fw.setFilePath(dir.filePath("index.otm"));
    if (fw.write(output, false)) {
        files << fw.fileName();
    }

    // Generates show.html
    output = QString(SHOW_HTML_TEMPLATE).arg(caption, showColumn);
    fw.setFilePath(dir.filePath("show.html"));
    if (fw.write(output, false)) {
        files << fw.fileName();
    }

    // Generates show.otm
    output = QString(SHOW_OTM_TEMPLATE).arg(varName.toLower(), _viewName, varName, showOtm, pkVarName);
    fw.setFilePath(dir.filePath("show.otm"));
    if (fw.write(output, false)) {
        files << fw.fileName();
    }

    // Generates entry.html
    output = QString(CREATE_HTML_TEMPLATE).arg(caption, entryColumn);
    fw.setFilePath(dir.filePath("create.html"));
    if (fw.write(output, false)) {
        files << fw.fileName();
    }

    // Generates entry.otm
    output = QString(CREATE_OTM_TEMPLATE).arg(varName.toLower(), varName, entryOtm);
    fw.setFilePath(dir.filePath("create.otm"));
    if (fw.write(output, false)) {
        files << fw.fileName();
    }

    // Generates edit.html
    output = QString(SAVE_HTML_TEMPLATE).arg(caption, editColumn);
    fw.setFilePath(dir.filePath("save.html"));
    if (fw.write(output, false)) {
        files << fw.fileName();
    }

    // Generates edit.otm
    output = QString(SAVE_OTM_TEMPLATE).arg(varName.toLower(), varName, pkVarName, editOtm);
    fw.setFilePath(dir.filePath("save.otm"));
    if (fw.write(output, false)) {
        files << fw.fileName();
    }

    return files;
}
