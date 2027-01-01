/* Copyright (c) 2012-2021, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "vueerbgenerator.h"
#include "filewriter.h"
#include "global.h"
#include "util.h"
#include <QList>
#include <QPair>


constexpr auto INDEX_TEMPLATE = R"~(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <title>%caption%: index</title>
  <script src="https://unpkg.com/vue@3"></script>
</head>
<body>
<div id="app"></div>

<!-- vue template -->
<script type="text/x-template" id="%varname%-index-template">
  <h1>Listing %caption%</h1>
  <p><a href="/%varname%/create">Create a new %caption%</a></p>
  <table border="1" cellpadding="5" style="border: 1px #d0d0d0 solid; border-collapse: collapse;">
    <tr>
%th%    </tr>
    <tr v-for="item in items">
%td%      <td>
        <a :href="`/%varname%/show/${item.%pkVarName%}`">Show</a> <a :href="`/%varname%/save/${item.%pkVarName%}`">Edit</a> <a href="#" @click.prevent="postRemove(`/%varname%/remove/${item.%pkVarName%}`)">Remove</a>
      </td>
    </tr>
  </table>
</script>

<!-- vue app main -->
<script>
Vue.createApp({
  setup() {
    return {
      items: <%==$ items %|% "{}" %>
    };
  },
  template: "#%varname%-index-template",
  methods: {
    postRemove: function(url) {
      if (confirm('Are you sure?')) {
        var f = document.createElement('form');
        document.body.appendChild(f);
        f.method = 'post';
        f.action = url;
        var i = document.createElement('input');
        f.appendChild(i);
        i.type = 'hidden';
        i.name = 'authenticity_token';
        i.value = '<%= authenticityToken() %>';
        f.submit();
      }
    }
  }
}).mount("#app");
</script>
</body>
</html>
)~";


constexpr auto SHOW_TEMPLATE = R"(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <title>%caption%: show</title>
  <script src="https://unpkg.com/vue@3"></script>
</head>
<body>
<div id="app"></div>

<!-- vue template -->
<script type="text/x-template" id="%varname%-show-template">
  <h1>Showing %caption%</h1>
  <p style="color: red">{{ error }}</p>
  <p style="color: green">{{ notice }}</p>
%showitems%  <a :href="`/%varname%/save/${item.%pkVarName%}`">Edit</a> |
  <a href="/%varname%/index">Back</a>
</script>

<!-- vue app main -->
<script>
Vue.createApp({
  setup() {
    return {
      item: <%==$ item %|% "{}" %>,
      error: '<%=$ error %>',
      notice: '<%=$ notice %>',
    };
  },
  template: "#%varname%-show-template",
}).mount("#app");
</script>
</body>
</html>
)";


constexpr auto CREATE_TEMPLATE = R"(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <title>%caption%: create</title>
  <script src="https://unpkg.com/vue@3"></script>
</head>
<body>
<div id="app"></div>

<!-- vue template -->
<script type="text/x-template" id="%varname%-create-template">
  <h1>New %caption%</h1>
  <p style="color: red">{{ error }}</p>
  <p style="color: green">{{ notice }}</p>
  <form action="/%varname%/create" enctype="multipart/form-data" method="post">
    <input type="hidden" name="authenticity_token" :value="authenticity_token" />
%entryitems%    <p>
      <input type="submit" value="Create" />
    </p>
  </form>
  <a href="/%varname%/index">Back</a>
</script>

<!-- vue app main -->
<script>
Vue.createApp({
  setup() {
    return {
      item: <%==$ item %|% "{}" %>,
      error: '<%=$ error %>',
      notice: '<%=$ notice %>',
      authenticity_token: '<%= authenticityToken() %>',
    };
  },
  template: "#%varname%-create-template",
}).mount("#app");
</script>
</body>
</html>
)";


constexpr auto SAVE_TEMPLATE = R"(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <title>%caption%: save</title>
  <script src="https://unpkg.com/vue@3"></script>
</head>
<body>
<div id="app"></div>

<!-- vue template -->
<script type="text/x-template" id="%varname%-save-template">
  <h1>Editing %caption%</h1>
  <p style="color: red"><%=$ error %></p>
  <p style="color: green"><%=$ notice %></p>
  <form :action="`/%varname%/save/${item.%pkVarName%}`" method="post">
    <input type="hidden" name="authenticity_token" :value="authenticity_token" />
%edititems%    <p>
      <input type="submit" value="Save" />
    </p>
  </form>
  <a :href="`/%varname%/show/${item.%pkVarName%}`">Show</a> |
  <a href="/%varname%/index">Back</a>
</script>

<!-- vue app main -->
<script>
Vue.createApp({
  setup() {
    return {
      item: <%==$ item %|% "{}" %>,
      error: '<%=$ error %>',
      notice: '<%=$ notice %>',
      authenticity_token: '<%= authenticityToken() %>',
    };
  },
  template: "#%varname%-save-template",
}).mount("#app");
</script>
</body>
</html>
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


VueErbGenerator::VueErbGenerator(const QString &view, const QList<QPair<QString, QMetaType::Type>> &fields, int pkIdx, int autoValIdx) :
    ErbGenerator(view, fields, pkIdx, autoValIdx)
{}


PlaceholderList VueErbGenerator::replaceList() const
{
    QString caption = enumNameToCaption(_viewName);
    QString varName = enumNameToVariableName(_viewName);
    const QPair<QString, QMetaType::Type> &pkFld = _fieldList[_primaryKeyIndex];
    QString pkVarName = fieldNameToVariableName(pkFld.first);

    // Generates index.html.erb
    QString th, td, showitems, entryitems, edititems;
    for (int i = 0; i < _fieldList.count(); ++i) {
        const QPair<QString, QMetaType::Type> &p = _fieldList[i];

        QString icap = fieldNameToCaption(p.first);
        QString ivar = fieldNameToVariableName(p.first);

        showitems += "  <dt>";
        showitems += icap;
        showitems += "</dt><dd>{{ ";
        showitems += "item." + ivar;
        showitems += " }}</dd><br>\n";

        if (!excludedColumn.contains(ivar, Qt::CaseInsensitive)) {
            th += "      <th>";
            th += icap;
            th += "</th>\n";

            td += "      <td>{{ item.";
            td += ivar;
            td += " }}</td>\n";

            if (i != _autoValueIndex) {  // case of not auto-value field
                entryitems += "    <p>\n      <label>";
                entryitems += icap;
                entryitems += "<br><input type=\"text\" name=\"";
                entryitems += varName + '[' + ivar + ']';
                entryitems += "\" :value=\"item.";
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
                edititems += " readonly=\"readonly\"";
            }
            edititems += " /></label>\n    </p>\n";
        }
    }

    PlaceholderList list = {
        {"varname", varName.toLower()},
        {"caption", caption},
        {"th", th},
        {"viewName", _viewName},
        {"varName", varName},
        {"td", td},
        {"pkVarName", pkVarName},
        {"showitems", showitems},
        {"entryitems", entryitems},
        {"edititems", edititems},
    };
    return list;
}


QString VueErbGenerator::indexTemplate() const
{
    return QLatin1String(INDEX_TEMPLATE);
}


QString VueErbGenerator::showTemplate() const
{
    return QLatin1String(SHOW_TEMPLATE);
}


QString VueErbGenerator::createTemplate() const
{
    return QLatin1String(CREATE_TEMPLATE);
}


QString VueErbGenerator::saveTemplate() const
{
    return QLatin1String(SAVE_TEMPLATE);
}