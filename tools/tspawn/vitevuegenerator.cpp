/* Copyright (c) 2025, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "vitevuegenerator.h"
#include "filewriter.h"
#include "util.h"
#include <QPair>


constexpr auto PAGE_TEMPLATE = R"(
<% tfetch(QJsonObject, props); %>
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <title>%ClassName%: %action%</title>
  <%== viteTags("src/main.js") %>
  <meta name="authenticity_token" content="<%= authenticityToken() %>">
</head>
<body>
<%== vueComponent("%ClassName%%Action%", props) %>
</body>
</html>
)";

constexpr auto TYPE_TEMPLATE = R"(
// The JSON object of the model %ClassName%
export type %ClassName% = {
%properties%}
)";

constexpr auto INDEX_VUE_TEMPLATE = R"~(
<script setup lang="ts">
import type { %ClassName% } from '../types/%ClassName%'

defineProps<{
    items: %ClassName%[]
}>()

const token: string = document.querySelector('meta[name="authenticity_token"]')?.getAttribute("content") ?? ""

const postRemove = (url: string) => {
    if (confirm("Are you sure?")) {
        const f = document.createElement("form")
        f.method = "post"
        f.action = url
        const i = document.createElement("input")
        i.type = "hidden"
        i.name = "authenticity_token"
        i.value = token
        f.appendChild(i)
        document.body.appendChild(f)
        f.submit()
    }
}
</script>

<template>
  <h1>Listing %caption%</h1>
  <p><a href="/%varName%/create">Create a new %caption%</a></p>
  <table cellpadding="5">
    <thead>
    <tr>
%th%    </tr>
    </thead>
    <tbody>
      <tr v-for="item in items">
%td%        <td>
          <a :href="`/%varName%/show/${item.%pkVarName%}`">Show</a> <a :href="`/%varName%/save/${item.%pkVarName%}`">Edit</a> <a href="#" @click.prevent="postRemove(`/%varName%/remove/${item.%pkVarName%}`)">Remove</a>
        </td>
      </tr>
    </tbody>
  </table>
</template>

<style scoped>
table {
  border-collapse: collapse;
}

table, th, td {
  border: 1px solid gray;
}
</style>
)~";

constexpr auto SHOW_VUE_TEMPLATE = R"(
<script setup lang="ts">
import type { %ClassName% } from '../types/%ClassName%'

defineProps<{
    item: %ClassName%
    notice: string,
    error: string,
}>()
</script>

<template>
  <h1>Showing %caption%</h1>
  <p style="color: green">{{ notice }}</p>
  <p style="color: red">{{ error }}</p>
%showitems%  <br>
  <a :href="`/%varName%/save/${item.%pkVarName%}`">Edit</a> |
  <a href="/%varName%/index">Back</a>
</template>

<style scoped>
</style>
)";

constexpr auto CREATE_VUE_TEMPLATE = R"(
<script setup lang="ts">
import type { %ClassName% } from '../types/%ClassName%'

defineProps<{
    item?: Partial<%ClassName%>
    error?: string
}>()

const token = document.querySelector('meta[name="authenticity_token"]')?.getAttribute('content') ?? ""
</script>

<template>
  <h1>New %caption%</h1>
  <p style="color: red">{{ error }}</p>
  <form action="/%varName%/create" enctype="multipart/form-data" method="post">
    <input type="hidden" name="authenticity_token" :value="token" />
%entryitems%    <p>
      <input type="submit" value="Create" />
    </p>
  </form>
  <a href="/%varName%/index">Back</a>
</template>

<style scoped>
</style>
)";

constexpr auto SAVE_VUE_TEMPLATE = R"(
<script setup lang="ts">
import type { %ClassName% } from '../types/%ClassName%'

defineProps<{
    item: Partial<%ClassName%>
    error: string
}>()

const token: string = document.querySelector('meta[name="authenticity_token"]')?.getAttribute("content") ?? ""
</script>

<template>
  <h1>Editing %caption%</h1>
  <p style="color: red">{{ error }}</p>
  <form :action="`/%varName%/save/${item.%pkVarName%}`" method="post">
    <input type="hidden" name="authenticity_token" :value="token" />
%edititems%    <p>
      <input type="submit" value="Save" />
    </p>
  </form>
  <a :href="`/%varName%/show/${item.%pkVarName%}`">Show</a> |
  <a href="/%varName%/index">Back</a>
</template>

<style scoped>
</style>
)";


const QStringList excludedColumn = {
    "created_at",
    "updated_at",
    "modified_at",
    "lock_revision",
    "createdAt",
    "updatedAt",
    "modifiedAt",
    "lockRevision",
};

namespace {

// Returns the TypeScript type of the JSON value that QJsonObject::fromVariantMap()
// creates from a value of the type
QString tsType(QMetaType::Type type)
{
    switch (type) {
    case QMetaType::Bool:
        return QStringLiteral("boolean");
    case QMetaType::Short:
    case QMetaType::UShort:
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::Long:
    case QMetaType::ULong:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Float:
    case QMetaType::Double:
        return QStringLiteral("number");
    case QMetaType::Char:  // not a number
    case QMetaType::SChar:
    case QMetaType::UChar:
    case QMetaType::QString:
    case QMetaType::QByteArray:
    case QMetaType::QDate:
    case QMetaType::QTime:
    case QMetaType::QDateTime:
    case QMetaType::QUuid:
        return QStringLiteral("string");
    case QMetaType::QStringList:
        return QStringLiteral("string[]");
    default:
        return QStringLiteral("unknown");
    }
}


const QStringList excludedDirName = {
    "layouts",
    "partial",
    "direct",
    "_src",
    "mailer",
};

}


 ViteVueGenerator::ViteVueGenerator(const QString &view, const QList<QPair<QString, QMetaType::Type>> &fields, int pkIdx, int autoValIdx) :
    _viewName(view), _fieldList(fields), _primaryKeyIndex(pkIdx), _autoValueIndex(autoValIdx)
{
}


// Writes the TypeScript type of the model. An existing file is overwritten
// without asking, as it consists only of the columns.
bool ViteVueGenerator::generateJsType(const QString &filePath) const
{
    QString properties;
    for (auto &field : _fieldList) {
        properties += "  " + fieldNameToVariableName(field.first) + ": " + tsType(field.second) + "\n";
    }

    const QList<QPair<QString, QString>> replaceList = {
        {"ClassName", _viewName},
        {"properties", properties},
    };
    return FileWriter(filePath).write(replaceholder(TYPE_TEMPLATE, replaceList), true);
}


bool ViteVueGenerator::generate(const QString &dstDir) const
{
    QDir dir(dstDir + _viewName.toLower());
    QString varName = enumNameToVariableName(_viewName);
    const QPair<QString, QMetaType::Type> &pkFld = _fieldList[_primaryKeyIndex];
    QString pkVarName = fieldNameToVariableName(pkFld.first);
    QString th, td, showitems, entryitems, edititems;

    // Generates view files
    for (int i = 0; i < _fieldList.count(); ++i) {
        const QPair<QString, QMetaType::Type> &p = _fieldList[i];

        QString icap = fieldNameToCaption(p.first);
        QString ivar = fieldNameToVariableName(p.first);

        showitems += "  <dt>";
        showitems += icap;
        showitems += "</dt><dd>{{ item.";
        showitems += ivar;
        showitems += " }}</dd>\n";

        if (!excludedColumn.contains(ivar, Qt::CaseInsensitive)) {
            th += "      <th>";
            th += icap;
            th += "</th>\n";
            td += "        <td>{{ item.";
            td += ivar;
            td += " }}</td>\n";

            if (i != _autoValueIndex) {  // case of not auto-value field
                entryitems += "    <p>\n      <label>";
                entryitems += icap;
                entryitems += "<br><input name=\"";
                entryitems += varName + '[' + ivar + ']';
                entryitems += "\" :value=\"item?.";
                entryitems += ivar;
                entryitems += "\" /></label>\n    </p>\n";
            }
            edititems += "    <p>\n      <label>";
            edititems += icap;
            edititems += "<br><input type=\"text\" name=\"";
            edititems += varName + '[' + ivar + ']';
            edititems += "\" :value=\"item.";
            edititems += ivar;
            edititems += "\"";

            if (p.first == pkFld.first) {
                edititems += " readonly";
            }
            edititems += " /></label>\n    </p>\n";
        }
    }

    QList<QPair<QString, QString>> replaceList = {
        {"ClassName", _viewName},
        {"caption", enumNameToCaption(_viewName)},
        {"varName", varName},
        {"th", th},
        {"td", td},
        {"pkVarName", pkVarName},
        {"showitems", showitems},
        {"entryitems", entryitems},
        {"edititems", edititems},
    };

    // Reserved word check
    if (excludedDirName.contains(dir.dirName())) {
        qCritical("Reserved word error. Please use another word.  View name: %s", qUtf8Printable(dir.dirName()));
        return false;
    }
    mkpath(dir);
    copy(dataDirPath + ".trim_mode", dir);

    if (_primaryKeyIndex < 0) {
        qWarning("Primary key not found. [view name: %s]", qUtf8Printable(_viewName));
        return false;
    }

    FileWriter fw;
    QString output;

    // ERB files, which only mount the Vue components
    for (const QString &action : QStringList {"index", "show", "create", "save"}) {
        QString actionName = action;
        actionName[0] = actionName[0].toUpper();

        output = replaceholder(PAGE_TEMPLATE, replaceList + QList<QPair<QString, QString>> {{"action", action}, {"Action", actionName}});
        fw.setFilePath(dir.filePath(action + ".erb"));
        if (!fw.write(output, false)) {
            return false;
        }
    }

    // Type of the props
    const QDir srcDir(QDir::cleanPath(dir.path() + "/../../frontend/src"));
    const QString typePath = srcDir.filePath("types/" + _viewName + ".ts");
    if (!generateJsType(typePath)) {
        return false;
    }

    // Vue files. Existing ones aren't overwritten, because users edit them.
    const QList<QPair<QString, QString>> components = {
        {"Index", INDEX_VUE_TEMPLATE},
        {"Show", SHOW_VUE_TEMPLATE},
        {"Create", CREATE_VUE_TEMPLATE},
        {"Save", SAVE_VUE_TEMPLATE},
    };
    bool skipped = false;

    for (auto &component : components) {
        const QString path = srcDir.filePath("components/" + _viewName + component.first + ".vue");
        if (QFile::exists(path)) {
            std::printf("  skipped   %s\n", qUtf8Printable(path));
            skipped = true;
            continue;
        }

        fw.setFilePath(path);
        if (!fw.write(replaceholder(component.second, replaceList), false)) {
            return false;
        }
    }

    if (skipped) {
        std::printf("\nThe existing Vue components were not changed. If the columns of the table have\n"
                    "changed, edit the skipped files according to %s.\n", qUtf8Printable(typePath));
    }
    return true;
}
